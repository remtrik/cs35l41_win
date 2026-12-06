#include "cs35l41.h"
#include "cs35l41_dsp.h"

#define WMFW_PROT_BUFFER_SIZE 0x85BC
#define COEF_PROT_BUFFER_SIZE 0x14DC

static const struct cs_dsp_region cs35l41_dsp1_regions[] = {
	{ .type = WMFW_HALO_PM_PACKED,	.base = CS35L41_DSP1_PMEM_0 },
	{ .type = WMFW_HALO_XM_PACKED,	.base = CS35L41_DSP1_XMEM_PACK_0 },
	{ .type = WMFW_HALO_YM_PACKED,	.base = CS35L41_DSP1_YMEM_PACK_0 },
	{. type = WMFW_ADSP2_XM,	.base = CS35L41_DSP1_XMEM_UNPACK24_0},
	{. type = WMFW_ADSP2_YM,	.base = CS35L41_DSP1_YMEM_UNPACK24_0},
};

struct cs_dsp_coeff_lookup {
	const char *name;
	INT32 name_len;
	INT32 alg_id;
	INT32 coeff_id;
};

static const struct cs_dsp_coeff_lookup cs_dsp_coeff_table[] = {
	{ "CSPL_COMMAND",            12, 0xcd,    CSPL_COEFF_CSPL_COMMAND },
	{ "CSPL_STATE",              10, 0xcd,    CSPL_COEFF_CSPL_STATE },
	{ "CAL_R",                    5, 0xcd,    CSPL_COEFF_CAL_R },
	{ "CAL_AMBIENT",             11, 0xcd,    CSPL_COEFF_CAL_AMBIENT },
	{ "CAL_STATUS",              10, 0xcd,    CSPL_COEFF_CAL_STATUS },
	{ "CAL_CHECKSUM",            12, 0xcd,    CSPL_COEFF_CAL_CHECKSUM },
	{ "CSPL_UPDATE_PARAMS_CONFIG", 25, 0xcd,  CSPL_COEFF_CSPL_UPDATE_PARAMS },
	{ "HALO_STATE",              10, 0x400a4, CSPL_COEFF_HALO_STATE },
};

static const struct reg_sequence cs35l41_fs_errata_patch[] = {
	{ CS35L41_DSP1_RX1_RATE,	0x00000001 },
	{ CS35L41_DSP1_RX2_RATE,	0x00000001 },
	{ CS35L41_DSP1_RX3_RATE,	0x00000001 },
	{ CS35L41_DSP1_RX4_RATE,	0x00000001 },
	{ CS35L41_DSP1_RX5_RATE,	0x00000001 },
	{ CS35L41_DSP1_RX6_RATE,	0x00000001 },
	{ CS35L41_DSP1_RX7_RATE,	0x00000001 },
	{ CS35L41_DSP1_RX8_RATE,	0x00000001 },
	{ CS35L41_DSP1_TX1_RATE,	0x00000001 },
	{ CS35L41_DSP1_TX2_RATE,	0x00000001 },
	{ CS35L41_DSP1_TX3_RATE,	0x00000001 },
	{ CS35L41_DSP1_TX4_RATE,	0x00000001 },
	{ CS35L41_DSP1_TX5_RATE,	0x00000001 },
	{ CS35L41_DSP1_TX6_RATE,	0x00000001 },
	{ CS35L41_DSP1_TX7_RATE,	0x00000001 },
	{ CS35L41_DSP1_TX8_RATE,	0x00000001 },
};

NTSTATUS cs35l41_write_fs_errata(PCS35L41_CONTEXT pDevice)
{
	NTSTATUS status = STATUS_SUCCESS;

	status = cs35l41_multi_reg_write(pDevice, cs35l41_fs_errata_patch,
				     ARRAY_SIZE(cs35l41_fs_errata_patch));
	if (!NT_SUCCESS(status))
		Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
			"Failed to write fs errata: 0x%x\n", status);

	return status;
}

_IRQL_requires_(PASSIVE_LEVEL)
NTSTATUS ReadRegistryString(PCS35L41_CONTEXT pDevice, PWSTR Name, UNICODE_STRING *Value)
{
	NTSTATUS status;

    WDFKEY      hKey = NULL;

    UNICODE_STRING valueName;
    WDFSTRING wdfString = NULL;

	status = WdfDeviceOpenRegistryKey(pDevice->FxDevice,
		PLUGPLAY_REGKEY_DRIVER,
		KEY_READ,
		WDF_NO_OBJECT_ATTRIBUTES,
		&hKey);
    if (!NT_SUCCESS(status))
    {
        Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
			"Failed to open regkey: 0x%x\n", status);
        return status;
    }

	WdfStringCreate(NULL, WDF_NO_OBJECT_ATTRIBUTES, &wdfString);
	RtlUnicodeStringInit(&valueName, Name);

	status = WdfRegistryQueryString(hKey, &valueName, wdfString);
	if (!NT_SUCCESS(status))
    {
        Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
			"Failed to to query string from registry: 0x%x\n", status);
		goto exit;
    }

    WdfStringGetUnicodeString(wdfString, &valueName);
    RtlCopyUnicodeString(Value, &valueName);

exit:
	if (wdfString != NULL)
		WdfObjectDelete(wdfString);
	WdfRegistryClose(hKey);

	return status;
}

_IRQL_requires_(PASSIVE_LEVEL)
NTSTATUS CopyFileToBuffer(UNICODE_STRING FileDOSPath, UINT8* Buffer, ULONG Length, PULONG BytesRead)
{
	NTSTATUS status = STATUS_SUCCESS;

	HANDLE handle = NULL;
	OBJECT_ATTRIBUTES objAttr;
	IO_STATUS_BLOCK ioStatusBlock;
	LARGE_INTEGER byteOffset;

	InitializeObjectAttributes(&objAttr,
		&FileDOSPath,
		OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE,
		NULL, NULL);

	status = ZwOpenFile(&handle,
		(GENERIC_READ | SYNCHRONIZE),
		&objAttr,
		&ioStatusBlock,
		FILE_SHARE_READ,
		FILE_SYNCHRONOUS_IO_NONALERT);
	if (!NT_SUCCESS(status))
    {
		Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
			"CopyFileToBuffer: Failed to open file 0x%x\n", status);
		goto end;
	}

	byteOffset.QuadPart = 0;
	status = ZwReadFile(handle, NULL, NULL, NULL, &ioStatusBlock,
            Buffer, Length, &byteOffset, NULL);
	if (!NT_SUCCESS(status))
    {
		Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
			"CopyFileToBuffer: Failed to copy file to buffer 0x%x\n", status);
		goto end;
	}

	if (BytesRead != NULL)
		*BytesRead = (ULONG)ioStatusBlock.Information;

end:
	if (handle != NULL)
		ZwClose(handle);

	return status;
}

_IRQL_requires_(PASSIVE_LEVEL)
static NTSTATUS LoadSettingsTxt(UNICODE_STRING filePath, PCS35L41_CONTEXT pDevice)
{
	NTSTATUS status;
	UINT8 buf[512];
	ULONG bytesRead = 0;

	status = CopyFileToBuffer(filePath, buf, sizeof(buf) - 1, &bytesRead);
	if (!NT_SUCCESS(status)) {
		Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
			"LoadSettings: Failed to read file: 0x%x\n", status);
		return status;
	}

	buf[bytesRead] = '\0';
	pDevice->settings_count = 0;

	CHAR *p = (CHAR *)buf;
	// val amount, val1, val2, .. , last val
	while (*p && pDevice->settings_count < CS35L41_MAX_SETTINGS) {
		while (*p == ' ' || *p == '\t') p++;
		if (*p == '\0') break;
		if (*p == ',' || *p == '\n' || *p == '\r') { p++; continue; }

		BOOLEAN neg = FALSE;
		if (*p == '-') { neg = TRUE; p++; }

		UINT32 val = 0;
		if (*p >= '0' && *p <= '9') {
			while (*p >= '0' && *p <= '9') {
				val = val * 10 + (*p - '0');
				p++;
			}
			pDevice->settings[pDevice->settings_count++] = neg ? -(INT32)val : (INT32)val;
		}
	}

	Cs35l41Print(DEBUG_LEVEL_INFO, DBG_INIT,
		"LoadSettings: Loaded %u values\n", pDevice->settings_count);

	return STATUS_SUCCESS;
}

UINT32 parse_sizes(UINT32 pos, UINT8 *wmfw_firmware)
{
	const struct wmfw_adsp2_sizes *adsp2_sizes;

	adsp2_sizes = (void *)&wmfw_firmware[pos];

	Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
		"wmfw: %d XM, %d YM %d PM, %d ZM\n",
		adsp2_sizes->xm, adsp2_sizes->ym,
		adsp2_sizes->pm, adsp2_sizes->zm);

	return pos + sizeof(*adsp2_sizes);
}

static const struct cs_dsp_region *cs_dsp_find_region(INT32 type)
{
	INT32 i;

	for (i = 0; i < ARRAY_SIZE(cs35l41_dsp1_regions); i++)
		if (cs35l41_dsp1_regions[i].type == type)
			return &cs35l41_dsp1_regions[i];

	return NULL;
}

const INT8 *cs_dsp_mem_region_name(UINT32 type)
{
	switch (type) {
	case WMFW_ADSP1_PM:
		return "PM";
	case WMFW_HALO_PM_PACKED:
		return "PM_PACKED";
	case WMFW_ADSP1_DM:
		return "DM";
	case WMFW_ADSP2_XM:
		return "XM";
	case WMFW_HALO_XM_PACKED:
		return "XM_PACKED";
	case WMFW_ADSP2_YM:
		return "YM";
	case WMFW_HALO_YM_PACKED:
		return "YM_PACKED";
	case WMFW_ADSP1_ZM:
		return "ZM";
	default:
		return NULL;
	}
}

static UINT32 region_to_reg(struct cs_dsp_region const *mem, UINT32 offset)
{
	switch (mem->type) {
	case WMFW_ADSP2_XM:
	case WMFW_ADSP2_YM:
		return mem->base + (offset * 4);
	case WMFW_HALO_XM_PACKED:
	case WMFW_HALO_YM_PACKED:
		return (mem->base + (offset * 3)) & ~0x3;
	case WMFW_HALO_PM_PACKED:
		return mem->base + (offset * 5);
	default:
		Cs35l41Print(DEBUG_LEVEL_INFO, DBG_INIT,
			"Unknown memory region type\n");
		return offset;
	}
}

static INT32 cs_dsp_coeff_parse_int(INT32 bytes, const UINT8 **pos)
{
	INT32 val = 0;

	switch (bytes) {
	case 2:
		val = *((UINT16 *)*pos);
		break;
	case 4:
		val = *((UINT32 *)*pos);
		break;
	default:
		break;
	}

	*pos += bytes;

	return val;
}

static INT32 cs_dsp_coeff_parse_string(INT32 bytes, const UINT8 **pos, const UINT8 **str)
{
	INT32 length;

	switch (bytes) {
	case 1:
		length = **pos;
		break;
	case 2:
		length = *((UINT16 *)*pos);
		break;
	default:
		return 0;
	}

	if (str)
		*str = *pos + bytes;

	*pos += ((length + bytes) + 3) & ~0x03;

	return length;
}

static inline void cs_dsp_coeff_parse_alg(const UINT8 **data,
					  struct cs_dsp_coeff_parsed_alg *blk)
{
	const struct wmfw_adsp_alg_data *raw;
	
	blk->id = cs_dsp_coeff_parse_int(sizeof(raw->id), data);
	blk->name_len = cs_dsp_coeff_parse_string(sizeof(UINT8), data,
							&blk->name);
	cs_dsp_coeff_parse_string(sizeof(UINT16), data, NULL);
	blk->ncoeff = cs_dsp_coeff_parse_int(sizeof(raw->ncoeff), data);

	Cs35l41Print(DEBUG_LEVEL_VERBOSE, DBG_INIT,
		"Algorithm ID: %#x\n", blk->id);
	Cs35l41Print(DEBUG_LEVEL_VERBOSE, DBG_INIT,
		"Algorithm name: %.*s\n", blk->name_len, blk->name);
	Cs35l41Print(DEBUG_LEVEL_VERBOSE, DBG_INIT,
		"# of coefficient descriptors: %#x\n", blk->ncoeff);
}

static inline void cs_dsp_coeff_parse_coeff(const UINT8 **data,
					    struct cs_dsp_coeff_parsed_coeff *blk)
{
	const struct wmfw_adsp_coeff_data *raw;
	const UINT8 *tmp;
	INT32 length;

	tmp = *data;
	blk->offset = cs_dsp_coeff_parse_int(sizeof(raw->hdr.offset), &tmp);
	blk->mem_type = cs_dsp_coeff_parse_int(sizeof(raw->hdr.type), &tmp);
	length = cs_dsp_coeff_parse_int(sizeof(raw->hdr.size), &tmp);
	blk->name_len = cs_dsp_coeff_parse_string(sizeof(UINT8), &tmp,
							&blk->name);
	cs_dsp_coeff_parse_string(sizeof(UINT8), &tmp, NULL);
	cs_dsp_coeff_parse_string(sizeof(UINT16), &tmp, NULL);
	blk->ctl_type = cs_dsp_coeff_parse_int(sizeof(raw->ctl_type), &tmp);
	blk->flags = cs_dsp_coeff_parse_int(sizeof(raw->flags), &tmp);
	blk->len = cs_dsp_coeff_parse_int(sizeof(raw->len), &tmp);

	*data = *data + sizeof(raw->hdr) + length;

	Cs35l41Print(DEBUG_LEVEL_VERBOSE, DBG_INIT,
		"\tCoefficient type: %#x\n", blk->mem_type);
	Cs35l41Print(DEBUG_LEVEL_VERBOSE, DBG_INIT,
		"\tCoefficient offset: %#x\n", blk->offset);
	Cs35l41Print(DEBUG_LEVEL_VERBOSE, DBG_INIT,
		"\tCoefficient name: %.*s\n", blk->name_len, blk->name);
	Cs35l41Print(DEBUG_LEVEL_VERBOSE, DBG_INIT,
		"\tCoefficient flags: %#x\n", blk->flags);
	Cs35l41Print(DEBUG_LEVEL_VERBOSE, DBG_INIT,
		"\tALSA control type: %#x\n", blk->ctl_type);
	Cs35l41Print(DEBUG_LEVEL_VERBOSE, DBG_INIT,
		"\tALSA control len: %#x\n", blk->len);
}

static NTSTATUS cs_dsp_parse_coeff(PCS35L41_CONTEXT pDevice, const struct wmfw_region *region)
{
	NTSTATUS status = STATUS_SUCCESS;

	struct cs_dsp_alg_region alg_region;
	struct cs_dsp_coeff_parsed_alg alg_blk;
	struct cs_dsp_coeff_parsed_coeff coeff_blk;
	const UINT8 *data = region->data;
	INT32 i;

	cs_dsp_coeff_parse_alg(&data, &alg_blk);
	for (i = 0; i < alg_blk.ncoeff; i++) {
		cs_dsp_coeff_parse_coeff(&data, &coeff_blk);

		switch (coeff_blk.ctl_type) {
		case WMFW_CTL_TYPE_BYTES:
			break;
		case WMFW_CTL_TYPE_ACKED:
			if (coeff_blk.flags & WMFW_CTL_FLAG_SYS)
				continue;	/* ignore */

			break;
		case WMFW_CTL_TYPE_HOSTEVENT:
		case WMFW_CTL_TYPE_FWEVENT:
			break;
		case WMFW_CTL_TYPE_HOST_BUFFER:
			break;
		default:
			Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
				"Unknown control type: %d\n",
				coeff_blk.ctl_type);
			return STATUS_UNSUCCESSFUL;
		}

		/* Store offsets for coefficients by name */
		for (INT32 j = 0; j < ARRAY_SIZE(cs_dsp_coeff_table); j++) {
			const struct cs_dsp_coeff_lookup *lk = &cs_dsp_coeff_table[j];
			if ((INT32)alg_blk.id == lk->alg_id &&
			    coeff_blk.name_len == lk->name_len &&
			    memcmp(coeff_blk.name, lk->name, lk->name_len) == 0) {
				pDevice->dsp.coeff_offsets.offset[lk->coeff_id] = coeff_blk.offset;
				pDevice->dsp.coeff_offsets.type[lk->coeff_id] = coeff_blk.mem_type;
				Cs35l41Print(DEBUG_LEVEL_INFO, DBG_INIT,
					"cs_dsp_parse_coeff: %s offset=0x%x type=0x%x\n",
					lk->name, coeff_blk.offset, coeff_blk.mem_type);
				break;
			}
		}

		alg_region.type = coeff_blk.mem_type;
		alg_region.alg = alg_blk.id;
	}

	return status;
}

NTSTATUS cs_dsp_load(PCS35L41_CONTEXT pDevice, UINT8 *wmfw_firmware, UINT32 file_size)
{
	NTSTATUS status = STATUS_SUCCESS;

	UINT32 pos = 0;
	const struct wmfw_header *header;
	const struct wmfw_footer *footer;
	const struct wmfw_region *region;
	const struct cs_dsp_region *mem;
	const INT8 *region_name;
	VOID *buf = NULL;
	UINT32 reg;
	INT32 regions = 0;
	INT32 offset, type;

	header = (VOID *)&wmfw_firmware[0];

	if (memcmp(&header->magic[0], "WMFW", 4) != 0) {
		Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
			"wmfw: invalid magic\n");
		goto end;
	}

	if (header->ver != 3) {
		Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
			"wmfw: unknown file format %d\n", header->ver);
		goto end;
	}

	//WMFW_HALO
	if (header->core != WMFW_HALO) {
		Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
			"wmfw: invalid core %d != 4(WMFW_HALO)\n", header->core);
		goto end;
	}

	pos = sizeof(*header);
	pos = parse_sizes(pos, wmfw_firmware);

	footer = (VOID *)&wmfw_firmware[pos];
	pos += sizeof(*footer);

	if (header->len != pos) {
		Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
			"wmfw: unexpected header length %d\n", header->len);
		goto end;
	}

	Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
		"wmfw: timestamp %llu\n", footer->timestamp);

	Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
		"wmfw: header core=%d ver=%d len=%d rev=0x%x\n",
		header->core, header->ver, header->len, header->rev);

	while (pos < file_size &&
		sizeof(*region) < file_size - pos) {

		region = (void *)&(wmfw_firmware[pos]);
		region_name = "Unknown";
		reg = 0;
		offset = region->offset & 0xffffff;
		type = _byteswap_ulong(region->type) & 0xff;

		switch (type) {
		case WMFW_NAME_TEXT:
			region_name = "Firmware name";
			break;
		case WMFW_ALGORITHM_DATA:
			region_name = "Algorithm";
			status = cs_dsp_parse_coeff(pDevice, region);
			if (!NT_SUCCESS(status))
				goto end;
			break;
		case WMFW_INFO_TEXT:
			region_name = "Information";
			break;
		case WMFW_ABSOLUTE:
			region_name = "Absolute";
			reg = offset;
			break;
		case WMFW_ADSP1_PM:
		case WMFW_ADSP1_DM:
		case WMFW_ADSP2_XM:
		case WMFW_ADSP2_YM:
		case WMFW_ADSP1_ZM:
		case WMFW_HALO_PM_PACKED:
		case WMFW_HALO_XM_PACKED:
		case WMFW_HALO_YM_PACKED:
			mem = cs_dsp_find_region(type);
			if (!mem) {
				Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
					"No region of type: %x\n", type);
				status = STATUS_UNSUCCESSFUL;
				goto end;
			}

			region_name = cs_dsp_mem_region_name(type);
			reg = region_to_reg(mem, offset);
			break;
		case 0x0:
			break;
		default:
			Cs35l41Print(DEBUG_LEVEL_INFO, DBG_INIT,
				    "wmfw.%d: Unknown region type %x at %d(%x)\n",
				    regions, type, pos, pos);
			break;
		}

		Cs35l41Print(DEBUG_LEVEL_VERBOSE, DBG_INIT,
			"wmfw.%d: %d bytes at %d in %s\n",
			regions, region->len, offset,
			region_name);

		if (region->len > file_size - pos - sizeof(*region)) {
			Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
				"wmfw.%d: %s region len %d bytes exceeds file length %d\n",
				regions, region_name,
				region->len, file_size);
			status = STATUS_UNSUCCESSFUL;
			goto end;
		}

		if (reg) {
			buf = ExAllocatePoolWithTag(
				NonPagedPoolNx,
				region->len,
				CS35L41_POOL_TAG
			);
			if (buf == NULL) {
				Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
					"wmfw.%d: Failed to allocate %d bytes\n",
					regions, region->len);
				status = STATUS_NO_MEMORY;
				goto end;
			}
			RtlCopyMemory(buf, region->data, region->len);

			Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
				"wmfw.%d: %s write %d bytes to 0x%x (off=0x%x)\n",
				regions, region_name, region->len, reg, offset);
			status = cs35l41_reg_bulk_write(pDevice, reg, buf, region->len);
			if (!NT_SUCCESS(status)) {
				Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
					"wmfw.%d: Failed to write %d bytes to 0x%x: 0x%x\n",
					regions, region->len, reg, status);
				ExFreePoolWithTag(buf, CS35L41_POOL_TAG);
				goto end;
			}
			ExFreePoolWithTag(buf, CS35L41_POOL_TAG);
		}

		pos += region->len + sizeof(*region);
		regions++;
	}

end:
	return status;
}

static void cs_dsp_parse_wmfw_v3_id_header(struct cs_dsp *dsp,
					   struct wmfw_v3_id_hdr *fw, size_t nalgs)
{
	dsp->fw_id = _byteswap_ulong(fw->id);
	dsp->fw_id_version = _byteswap_ulong(fw->ver);
	dsp->fw_vendor_id = _byteswap_ulong(fw->vendor_id);

	Cs35l41Print(DEBUG_LEVEL_INFO, DBG_INIT,
		"Firmware: %x vendor: 0x%x v%d.%d.%d, %d algorithms\n",
		dsp->fw_id, dsp->fw_vendor_id,
		(dsp->fw_id_version & 0xff0000) >> 16,
		(dsp->fw_id_version & 0xff00) >> 8, dsp->fw_id_version & 0xff,
		nalgs);
}

static NTSTATUS cs_dsp_create_region(struct cs_dsp *dsp,
						      INT32 type, UINT32 id,
						      UINT32 ver, UINT32 base)
{
	struct cs_dsp_alg_region alg_region;

	alg_region.type = type;
	alg_region.alg = _byteswap_ulong(id);
	alg_region.ver = _byteswap_ulong(ver);
	alg_region.base = _byteswap_ulong(base);

	if (dsp->alg_regions == NULL && dsp->alg_regions_size == 0) {
		dsp->alg_regions = ExAllocatePoolWithTag(
			NonPagedPoolNx,
			sizeof(struct cs_dsp_alg_region),
			CS35L41_POOL_TAG
		);
		if (dsp->alg_regions == NULL)
			return STATUS_NO_MEMORY;
		RtlCopyMemory(dsp->alg_regions, &alg_region, sizeof(struct cs_dsp_alg_region));
		dsp->alg_regions_size = sizeof(alg_region);
	}
	else {
		struct cs_dsp_alg_region *new_alg_regions = ExAllocatePoolWithTag(
			NonPagedPoolNx,
			dsp->alg_regions_size + sizeof(alg_region),
			CS35L41_POOL_TAG
		);
		if (new_alg_regions == NULL)
			return STATUS_NO_MEMORY;
		RtlCopyMemory(new_alg_regions, dsp->alg_regions, dsp->alg_regions_size);
		ExFreePoolWithTag(dsp->alg_regions, CS35L41_POOL_TAG);
		RtlCopyMemory(new_alg_regions + (dsp->alg_regions_size / sizeof(struct cs_dsp_alg_region)), &alg_region, sizeof(struct cs_dsp_alg_region));
		dsp->alg_regions = new_alg_regions;
		dsp->alg_regions_size = dsp->alg_regions_size + sizeof(struct cs_dsp_alg_region);
	}

	return STATUS_SUCCESS;
}

static NTSTATUS cs_dsp_create_regions(struct cs_dsp *dsp, UINT32 id, UINT32 ver,
				 INT32 nregions, const INT32 *type, UINT32 *base)
{
	NTSTATUS status = STATUS_SUCCESS;
	INT32 i;

	for (i = 0; i < nregions; i++) {
		status = cs_dsp_create_region(dsp, type[i], id, ver, base[i]);
		if (!NT_SUCCESS(status))
			return status;
	}

	return status;
}

static NTSTATUS cs_dsp_halo_create_regions(struct cs_dsp *dsp, UINT32 id, UINT32 ver,
				      UINT32 xm_base, UINT32 ym_base)
{
	static const INT32 types[] = {
		WMFW_ADSP2_XM, WMFW_HALO_XM_PACKED,
		WMFW_ADSP2_YM, WMFW_HALO_YM_PACKED
	};
	UINT32 bases[] = { xm_base, xm_base, ym_base, ym_base };

	return cs_dsp_create_regions(dsp, id, ver, ARRAY_SIZE(types), types, bases);
}

static VOID *cs_dsp_read_algs(PCS35L41_CONTEXT pDevice, size_t n_algs,
			      const struct cs_dsp_region *mem,
			      UINT32 pos, UINT32 len)
{
	NTSTATUS status = STATUS_SUCCESS;

	VOID *alg;
	UINT32 reg;
	UINT32 val; //big endian

	if (n_algs == 0) {
		Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT, "No algorithms\n");
		return NULL;
	}

	if (n_algs > 1024) {
		Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT, "Algorithm count %zx excessive\n", n_algs);
		return NULL;
	}

	/* Read the terminator first to validate the length */
	reg = region_to_reg(mem, pos + len);

	status = cs35l41_reg_bulk_read(pDevice, reg, &val, sizeof(val));
	if (!NT_SUCCESS(status)) {
		Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
			"Failed to read algorithm list end: %d\n", status);
		return NULL;
	}

	if (_byteswap_ulong(val) != 0xbedead)
		Cs35l41Print(DEBUG_LEVEL_INFO, DBG_INIT,
			"Algorithm list end %x 0x%x != 0xbedead\n",
			reg, _byteswap_ulong(val));

	/* Convert length from DSP words to bytes */
	len *= sizeof(UINT32);

	alg = ExAllocatePoolWithTag(
		NonPagedPoolNx,
		len,
		CS35L41_POOL_TAG
	);

	if (alg == NULL) {
		Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
			"Failed to allocate algorithm list (%d bytes)\n", len);
		return NULL;
	}

	reg = region_to_reg(mem, pos);

	status = cs35l41_reg_bulk_read(pDevice, reg, alg, len);
	if (!NT_SUCCESS(status)) {
		Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
			"Failed to read algorithm list: %d\n", status);
		ExFreePoolWithTag(alg, CS35L41_POOL_TAG);
		return NULL;
	}

	return alg;
}

#pragma warning(disable:4133)
static NTSTATUS cs_setup_algs(PCS35L41_CONTEXT pDevice, struct cs_dsp *dsp)
{
	NTSTATUS status = STATUS_SUCCESS;

	struct wmfw_halo_id_hdr halo_id;
	struct wmfw_halo_alg_hdr *halo_alg;
	const struct cs_dsp_region *mem;
	UINT32 pos, len;
	size_t n_algs;
	INT32 i;

	mem = cs_dsp_find_region(WMFW_ADSP2_XM);
	if (!mem) {
		Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
			"cs_setup_algs: No XM region found\n");
		return STATUS_UNSUCCESSFUL;
	}

	Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
		"cs_setup_algs: Reading halo_id from XM base 0x%x\n", mem->base);
	status = cs35l41_reg_bulk_read(pDevice, mem->base, &halo_id,
			      sizeof(halo_id));
	if (!NT_SUCCESS(status)) {
		Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
			"Failed to read algorithm info: 0x%x\n", status);
		return status;
	}

	n_algs = _byteswap_ulong(halo_id.n_algs);

	Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
		"cs_setup_algs: fw_id=0x%x fw_ver=0x%x vendor=0x%x\n",
		_byteswap_ulong(halo_id.fw.id),
		_byteswap_ulong(halo_id.fw.ver),
		_byteswap_ulong(halo_id.fw.vendor_id));
	Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
		"cs_setup_algs: xm_base=0x%x xm_size=0x%x ym_base=0x%x ym_size=0x%x n_algs=%d\n",
		_byteswap_ulong(halo_id.xm_base),
		_byteswap_ulong(halo_id.xm_size),
		_byteswap_ulong(halo_id.ym_base),
		_byteswap_ulong(halo_id.ym_size),
		n_algs);

	cs_dsp_parse_wmfw_v3_id_header(dsp, &halo_id.fw, n_algs);

	status = cs_dsp_halo_create_regions(dsp, halo_id.fw.id, halo_id.fw.ver,
					 halo_id.xm_base, halo_id.ym_base);
	if (!NT_SUCCESS(status))
		return status;

	/* Calculate offset and length in DSP words */
	pos = sizeof(halo_id) / sizeof(UINT32);
	len = (UINT32)((sizeof(*halo_alg) * n_algs) / sizeof(UINT32));

	halo_alg = cs_dsp_read_algs(pDevice, n_algs, mem, pos, len);
	if (halo_alg == NULL) {
		Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
			"cs_setup_algs: Failed to read algorithm list\n");
		return STATUS_UNSUCCESSFUL;
	}

	for (i = 0; i < n_algs; i++) {
		Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
			"cs_setup_algs: alg[%d] ID=0x%x ver=0x%x XM_base=0x%x YM_base=0x%x\n",
			i, _byteswap_ulong(halo_alg[i].alg.id),
			_byteswap_ulong(halo_alg[i].alg.ver),
			_byteswap_ulong(halo_alg[i].xm_base),
			_byteswap_ulong(halo_alg[i].ym_base));

		status = cs_dsp_halo_create_regions(dsp, halo_alg[i].alg.id,
						 halo_alg[i].alg.ver,
						 halo_alg[i].xm_base,
						 halo_alg[i].ym_base);
		if (!NT_SUCCESS(status))
			goto out;
	}

out:
	ExFreePoolWithTag(halo_alg, CS35L41_POOL_TAG);
	return status;
}

struct cs_dsp_alg_region *cs_dsp_find_alg_region(PCS35L41_CONTEXT pDevice, INT32 type, UINT32 id)
{
	struct cs_dsp_alg_region *alg_region;

	for (INT32 i = 0; i < (pDevice->dsp.alg_regions_size / sizeof(struct cs_dsp_alg_region)); i++)
		if (id == pDevice->dsp.alg_regions[i].alg &&
			type == pDevice->dsp.alg_regions[i].type)
		{
			alg_region = &pDevice->dsp.alg_regions[i];
			return alg_region;
		}

	return NULL;
}

NTSTATUS cs_dsp_load_coeff(PCS35L41_CONTEXT pDevice, UINT8 *coeff_firmware, UINT32 file_size)
{
	NTSTATUS status = STATUS_SUCCESS;

	struct wmfw_coeff_hdr *hdr;
	struct wmfw_coeff_item *blk;
	const struct cs_dsp_region *mem;
	struct cs_dsp_alg_region *alg_region;
	const INT8 *region_name;
	UINT32 pos, blocks, type, offset, reg, version;
	VOID *buf;

	hdr = (void *)&coeff_firmware[0];
	if (memcmp(hdr->magic, "WMDR", 4) != 0) {
		Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
			"coef: invalid coefficient magic\n");
		goto end;
	}

	switch (_byteswap_ulong(hdr->rev) & 0xff) {
	case 1:
	case 2:
		break;
	default:
		Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
			"coef: Unsupported coefficient file format %d\n",
			_byteswap_ulong(hdr->rev) & 0xff);
		status = STATUS_UNSUCCESSFUL;
		goto end;
	}

	Cs35l41Print(DEBUG_LEVEL_INFO, DBG_INIT,
		"coef: v%d.%d.%d\n",
		(hdr->ver >> 16) & 0xff,
		(hdr->ver >>  8) & 0xff,
		hdr->ver & 0xff);

	pos = hdr->len;

	blocks = 0;

	while (pos < file_size &&
	       sizeof(*blk) < file_size - pos) {
		blk = (void *)(&coeff_firmware[pos]);

		type = _byteswap_ushort(blk->type) >> 8;
		offset = blk->offset;
		version = blk->ver >> 8;

		Cs35l41Print(DEBUG_LEVEL_INFO, DBG_INIT,
			"coef.%d: %x v%d.%d.%d\n",
			blocks, blk->id,
			(blk->ver >> 16) & 0xff,
			(blk->ver >>  8) & 0xff,
			blk->ver & 0xff);
		Cs35l41Print(DEBUG_LEVEL_INFO, DBG_INIT,
			"coef.%d: %d bytes at 0x%x in %x\n",
			blocks, blk->len, offset, type);

		reg = 0;
		region_name = "Unknown";
		switch (type) {
		case WMFW_NAME_TEXT:
			break;
		case WMFW_INFO_TEXT:
		case WMFW_METADATA:
			break;
		case WMFW_ABSOLUTE:
			if (blk->id == pDevice->dsp.fw_id &&
			    offset == 0) {
				region_name = "global coefficients";
				mem = cs_dsp_find_region(type);
				if (!mem) {
					Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT, "No ZM\n");
					break;
				}
				reg = region_to_reg(mem, 0);

			} else {
				region_name = "register";
				reg = offset;
			}
			break;

		case WMFW_ADSP1_DM:
		case WMFW_ADSP1_ZM:
		case WMFW_ADSP2_XM:
		case WMFW_ADSP2_YM:
		case WMFW_HALO_XM_PACKED:
		case WMFW_HALO_YM_PACKED:
		case WMFW_HALO_PM_PACKED:
			Cs35l41Print(DEBUG_LEVEL_VERBOSE, DBG_INIT,
				"coef.%d: %d bytes in %x for %x\n",
				blocks, blk->len,
				type, blk->id);

			region_name = cs_dsp_mem_region_name(type);
			mem = cs_dsp_find_region(type);
			if (!mem) {
				Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
					"No base for region %x\n", type);
				break;
			}

			alg_region = cs_dsp_find_alg_region(pDevice, type, blk->id);
			if (alg_region) {
				if (version != alg_region->ver)
					Cs35l41Print(DEBUG_LEVEL_INFO, DBG_INIT,
						"Algorithm coefficient version %d.%d.%d but expected %d.%d.%d\n",
						(version >> 16) & 0xFF,
						(version >> 8) & 0xFF,
						version & 0xFF,
						(alg_region->ver >> 16) & 0xFF,
						(alg_region->ver >> 8) & 0xFF,
						alg_region->ver & 0xFF);

				reg = alg_region->base;
				reg = region_to_reg(mem, reg);
				reg += offset;
			} else {
				Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
					"No %s for algorithm %x\n",
					region_name, blk->id);
			}
			break;

		case 0x0:
			break;
		default:
			Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
				"coef.%d: Unknown region type %x at %d\n",
				blocks, type, pos);
			break;
		}

		if (reg) {
			if (blk->len > file_size - pos - sizeof(*blk)) {
				Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
					"coef.%d: %s region len %d bytes exceeds file length %d\n",
					blocks, region_name, blk->len,
					file_size);
				status = STATUS_UNSUCCESSFUL;
				goto end;
			}

			buf = ExAllocatePoolWithTag(
				NonPagedPoolNx,
				blk->len,
				CS35L41_POOL_TAG
			);
			if (buf == NULL) {
				Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
					"coef.%d: Failed to allocate %d bytes\n",
					blocks, blk->len);
				status = STATUS_NO_MEMORY;
				goto end;
			}
			RtlCopyMemory(buf, blk->data, blk->len);

			Cs35l41Print(DEBUG_LEVEL_INFO, DBG_INIT,
				"coef.%d: Writing %d bytes at %x\n",
				blocks, blk->len, reg);
			status = cs35l41_reg_bulk_write(pDevice, reg, buf, blk->len);
			if (!NT_SUCCESS(status)) {
				Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
					"coef.%d: Failed to write to %x in %s: %d\n",
					blocks, reg, region_name, status);
			}
			ExFreePoolWithTag(buf, CS35L41_POOL_TAG);
		}

		pos += (blk->len + sizeof(*blk) + 3) & ~0x03;
		blocks++;
	}

end:
	return status;
}

static NTSTATUS cs_dsp_resolve_coeff_addrs(PCS35L41_CONTEXT pDevice)
{
	struct cs_dsp_coeff_offsets *offs = &pDevice->dsp.coeff_offsets;
	struct cs_dsp_coeff_addrs *addrs = &pDevice->dsp.coeff_addrs;
	const struct cs_dsp_region *mem;
	struct cs_dsp_alg_region *alg;

	for (INT32 i = 0; i < CSPL_COEFF_COUNT; i++) {
		if (offs->type[i] == 0)
			continue;

		alg = cs_dsp_find_alg_region(pDevice, offs->type[i], cs_dsp_coeff_table[i].alg_id);
		mem = cs_dsp_find_region(offs->type[i]);
		if (alg && mem) {
			addrs->addr[i] = region_to_reg(mem, alg->base + offs->offset[i]);
			Cs35l41Print(DEBUG_LEVEL_INFO, DBG_INIT,
				"cs_dsp_resolve: %s = 0x%x (base=0x%x, offset=0x%x)\n",
				cs_dsp_coeff_table[i].name, addrs->addr[i], alg->base, offs->offset[i]);
		}
	}

	addrs->valid = TRUE;
	for (INT32 i = 0; i < CSPL_COEFF_COUNT; i++) {
		if (addrs->addr[i] == 0) {
			addrs->valid = FALSE;
			break;
		}
	}

	if (!addrs->valid) {
		Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
			"cs_dsp_resolve: Failed to resolve all coefficient addresses\n");
		return STATUS_UNSUCCESSFUL;
	}

	return STATUS_SUCCESS;
}

NTSTATUS cs_dsp_power_up(PCS35L41_CONTEXT pDevice, UINT8 *wmfw_firmware, UINT32 wmfw_size, UINT8 *coeff_firmware, UINT32 coeff_size)
{
	NTSTATUS status = STATUS_SUCCESS;

	struct cs_dsp *dsp;
	dsp = &pDevice->dsp;

	Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
		"cs_dsp_power_up: loading WMFW (%d bytes) + COEF (%d bytes)\n",
		wmfw_size, coeff_size);

	status = cs_dsp_load(pDevice, wmfw_firmware, wmfw_size);
	if (!NT_SUCCESS(status)) {
		Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
			"cs_dsp_power_up: cs_dsp_load failed 0x%x\n", status);
		return status;
	}

	Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
		"cs_dsp_power_up: setting up algorithms\n");
	status = cs_setup_algs(pDevice, dsp);
	if (!NT_SUCCESS(status)) {
		Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
			"cs_dsp_power_up: cs_setup_algs failed 0x%x\n", status);
		return status;
	}

	Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
		"cs_dsp_power_up: resolving coefficient addresses\n");
	status = cs_dsp_resolve_coeff_addrs(pDevice);
	if (!NT_SUCCESS(status)) {
		Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
			"cs_dsp_power_up: cs_dsp_resolve_coeff_addrs failed 0x%x\n", status);
		return status;
	}

	Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
		"cs_dsp_power_up: loading coefficients\n");
	status = cs_dsp_load_coeff(pDevice, coeff_firmware, coeff_size);
	if (!NT_SUCCESS(status)) {
		Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
			"cs_dsp_power_up: cs_dsp_load_coeff failed 0x%x\n", status);
		return status;
	}

	dsp->booted = TRUE;

	Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
		"cs_dsp_power_up: SUCCESS\n");

	return status;
}

NTSTATUS wm_adsp_power_up(PCS35L41_CONTEXT pDevice)
{
	NTSTATUS status = STATUS_SUCCESS;

	UINT8 *wmfw_firmware = NULL;
	UINT8 *coeff_firmware = NULL;
	ULONG wmfw_bytes_read = 0;
	ULONG coeff_bytes_read = 0;

	DECLARE_UNICODE_STRING_SIZE(wmfwPath, 256 * sizeof(WCHAR));
	DECLARE_UNICODE_STRING_SIZE(wmfwFullPath, 256 * sizeof(WCHAR));
	DECLARE_UNICODE_STRING_SIZE(coefPath, 256 * sizeof(WCHAR));
	DECLARE_UNICODE_STRING_SIZE(coefFullPath, 256 * sizeof(WCHAR));
	DECLARE_UNICODE_STRING_SIZE(settingsPath, 256 * sizeof(WCHAR));
	DECLARE_UNICODE_STRING_SIZE(settingsFullPath, 256 * sizeof(WCHAR));

	wmfw_firmware = (UINT8 *)ExAllocatePoolWithTag(
        NonPagedPoolNx,
        WMFW_PROT_BUFFER_SIZE,
        CS35L41_POOL_TAG
    );

	coeff_firmware = (UINT8 *)ExAllocatePoolWithTag(
        NonPagedPoolNx,
        COEF_PROT_BUFFER_SIZE,
        CS35L41_POOL_TAG
    );

	if (wmfw_firmware == NULL || coeff_firmware == NULL) {
		Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
			"Failed to allocate firmware buffers\n");
		status = STATUS_NO_MEMORY;
		goto end;
	}

	status = ReadRegistryString(pDevice, L"WMFWPath", &wmfwPath);
	if (!NT_SUCCESS(status))
    {
        Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
			"Failed to get WMFWPath: 0x%x\n", status);
		goto end;
    }

	switch (pDevice->UID) {
        case 0:
            ReadRegistryString(pDevice, L"COEFPath0", &coefPath);
            break;
        case 1:
            ReadRegistryString(pDevice, L"COEFPath1", &coefPath);
            break;
        case 2:
            ReadRegistryString(pDevice, L"COEFPath2", &coefPath);
            break;
        case 3:
            ReadRegistryString(pDevice, L"COEFPath3", &coefPath);
            break;
        default:
            status = STATUS_INVALID_PARAMETER;
            goto end;
    }
	if (!NT_SUCCESS(status))
    {
        Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
			"Failed to get COEFPath%d: 0x%x\n", pDevice->UID, status);
		goto end;
    }

	RtlAppendUnicodeToString(&wmfwFullPath, L"\\DosDevices\\");
	RtlUnicodeStringCat(&wmfwFullPath, &wmfwPath);

	RtlAppendUnicodeToString(&coefFullPath, L"\\DosDevices\\");
	RtlUnicodeStringCat(&coefFullPath, &coefPath);

	status = CopyFileToBuffer(wmfwFullPath, wmfw_firmware, WMFW_PROT_BUFFER_SIZE, &wmfw_bytes_read);
	if (!NT_SUCCESS(status))
    {
        Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
			"Failed to get wmfw file: 0x%x\n", status);
		goto end;
    }
	status = CopyFileToBuffer(coefFullPath, coeff_firmware, COEF_PROT_BUFFER_SIZE, &coeff_bytes_read);
	if (!NT_SUCCESS(status))
    {
        Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
			"Failed to get coef file: 0x%x\n", status);
		goto end;
    }

	status = cs_dsp_power_up(pDevice, wmfw_firmware, wmfw_bytes_read, coeff_firmware, coeff_bytes_read);
	if (!NT_SUCCESS(status))
    {
        Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
			"Failed to start DSP: 0x%x\n", status);
		goto end;
    }

	pDevice->settings_count = 0;

	{
		NTSTATUS settings_status = STATUS_NOT_FOUND;
		switch (pDevice->UID) {
		case 0:
			settings_status = ReadRegistryString(pDevice, L"SettingsPath0", &settingsPath);
			break;
		case 1:
			settings_status = ReadRegistryString(pDevice, L"SettingsPath1", &settingsPath);
			break;
		case 2:
			settings_status = ReadRegistryString(pDevice, L"SettingsPath2", &settingsPath);
			break;
		case 3:
			settings_status = ReadRegistryString(pDevice, L"SettingsPath3", &settingsPath);
			break;
		}

		if (NT_SUCCESS(settings_status) && settingsPath.Length > 0) {
			RtlAppendUnicodeToString(&settingsFullPath, L"\\DosDevices\\");
			RtlUnicodeStringCat(&settingsFullPath, &settingsPath);
			LoadSettingsTxt(settingsFullPath, pDevice);
		} else {
			Cs35l41Print(DEBUG_LEVEL_INFO, DBG_INIT,
				"No SettingsPath%d in registry, using defaults\n", pDevice->UID);
		}
	}

end:
    ExFreePoolWithTag((UINT8 *)wmfw_firmware, CS35L41_POOL_TAG);
    ExFreePoolWithTag((UINT8 *)coeff_firmware, CS35L41_POOL_TAG);

	return status;
}

static NTSTATUS cs_dsp_halo_configure_mpu(PCS35L41_CONTEXT pDevice, UINT32 lock_regions)
{
	struct reg_sequence config[] = {
		{ CS35L41_DSP1_CTRL_BASE + HALO_MPU_LOCK_CONFIG,     0x5555 },
		{ CS35L41_DSP1_CTRL_BASE + HALO_MPU_LOCK_CONFIG,     0xAAAA },
		{ CS35L41_DSP1_CTRL_BASE + HALO_MPU_XMEM_ACCESS_0,   0xFFFFFFFF },
		{ CS35L41_DSP1_CTRL_BASE + HALO_MPU_YMEM_ACCESS_0,   0xFFFFFFFF },
		{ CS35L41_DSP1_CTRL_BASE + HALO_MPU_WINDOW_ACCESS_0, lock_regions },
		{ CS35L41_DSP1_CTRL_BASE + HALO_MPU_XREG_ACCESS_0,   lock_regions },
		{ CS35L41_DSP1_CTRL_BASE + HALO_MPU_YREG_ACCESS_0,   lock_regions },
		{ CS35L41_DSP1_CTRL_BASE + HALO_MPU_XMEM_ACCESS_1,   0xFFFFFFFF },
		{ CS35L41_DSP1_CTRL_BASE + HALO_MPU_YMEM_ACCESS_1,   0xFFFFFFFF },
		{ CS35L41_DSP1_CTRL_BASE + HALO_MPU_WINDOW_ACCESS_1, lock_regions },
		{ CS35L41_DSP1_CTRL_BASE + HALO_MPU_XREG_ACCESS_1,   lock_regions },
		{ CS35L41_DSP1_CTRL_BASE + HALO_MPU_YREG_ACCESS_1,   lock_regions },
		{ CS35L41_DSP1_CTRL_BASE + HALO_MPU_XMEM_ACCESS_2,   0xFFFFFFFF },
		{ CS35L41_DSP1_CTRL_BASE + HALO_MPU_YMEM_ACCESS_2,   0xFFFFFFFF },
		{ CS35L41_DSP1_CTRL_BASE + HALO_MPU_WINDOW_ACCESS_2, lock_regions },
		{ CS35L41_DSP1_CTRL_BASE + HALO_MPU_XREG_ACCESS_2,   lock_regions },
		{ CS35L41_DSP1_CTRL_BASE + HALO_MPU_YREG_ACCESS_2,   lock_regions },
		{ CS35L41_DSP1_CTRL_BASE + HALO_MPU_XMEM_ACCESS_3,   0xFFFFFFFF },
		{ CS35L41_DSP1_CTRL_BASE + HALO_MPU_YMEM_ACCESS_3,   0xFFFFFFFF },
		{ CS35L41_DSP1_CTRL_BASE + HALO_MPU_WINDOW_ACCESS_3, lock_regions },
		{ CS35L41_DSP1_CTRL_BASE + HALO_MPU_XREG_ACCESS_3,   lock_regions },
		{ CS35L41_DSP1_CTRL_BASE + HALO_MPU_YREG_ACCESS_3,   lock_regions },
		{ CS35L41_DSP1_CTRL_BASE + HALO_MPU_LOCK_CONFIG,     0 },
	};

	return cs35l41_multi_reg_write(pDevice, config, ARRAY_SIZE(config));
}

static NTSTATUS cs_dsp_halo_start_core(PCS35L41_CONTEXT pDevice)
{
	NTSTATUS status = STATUS_SUCCESS;

	status = cs35l41_reg_update_bits(pDevice, CS35L41_DSP1_CTRL_BASE + HALO_CCM_CORE_CONTROL,
				 HALO_CORE_RESET | HALO_CORE_EN,
				 HALO_CORE_RESET | HALO_CORE_EN);
	if (!NT_SUCCESS(status))
		return status;

	return cs35l41_reg_update_bits(pDevice, CS35L41_DSP1_CTRL_BASE + HALO_CCM_CORE_CONTROL,
				  HALO_CORE_RESET, 0);
}

VOID cs_dsp_halo_stop_core(PCS35L41_CONTEXT pDevice)
{
	cs35l41_reg_update_bits(pDevice, CS35L41_DSP1_CTRL_BASE + HALO_CCM_CORE_CONTROL,
			   HALO_CORE_EN, 0);

	/* reset halo core with CORE_SOFT_RESET */
	cs35l41_reg_update_bits(pDevice, CS35L41_DSP1_CTRL_BASE + HALO_CORE_SOFT_RESET,
			   HALO_CORE_SOFT_RESET_MASK, 1);
}

NTSTATUS cs35l41_dsp_configure(PCS35L41_CONTEXT pDevice)
{
	NTSTATUS status = STATUS_SUCCESS;
	UINT32 cal_r = 9883, cal_checksum = 9884;
	struct cs_dsp_coeff_addrs *addrs = &pDevice->dsp.coeff_addrs;

	if (!addrs->valid) {
		Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
			"cs35l41_dsp_configure: coefficient addresses not resolved\n");
		return STATUS_UNSUCCESSFUL;
	}

	switch (pDevice->UID) {
	case 0:
		cal_r = 9883;
		cal_checksum = 9884;
		break;
	case 1:
		cal_r = 9546;
		cal_checksum = 9547;
		break;
	case 2:
		cal_r = 9913;
		cal_checksum = 9914;
		break;
	case 3:
		cal_r = 9438;
		cal_checksum = 9439;
		break;
	default:
		cal_r = 8392;
		cal_checksum = 8393;
		break;
	}

	cs35l41_reg_write(pDevice, addrs->addr[CSPL_COEFF_CAL_AMBIENT], 30);
	cs35l41_reg_write(pDevice, addrs->addr[CSPL_COEFF_CAL_R], cal_r);
	cs35l41_reg_write(pDevice, addrs->addr[CSPL_COEFF_CAL_CHECKSUM], cal_checksum);

	cs35l41_reg_write(pDevice, addrs->addr[CSPL_COEFF_CAL_STATUS], 1);

	return status;
}

NTSTATUS cs35l41_dsp_apply_settings(PCS35L41_CONTEXT pDevice)
{
	NTSTATUS status = STATUS_SUCCESS;
	struct cs_dsp_coeff_addrs *addrs = &pDevice->dsp.coeff_addrs;
	UINT32 settings_be[CS35L41_MAX_SETTINGS];
	UINT32 readback = 0;
	UINT32 st_ctl = 0;
	BOOLEAN fw_running = FALSE;

	if (!addrs->valid) {
		Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
			"cs35l41_dsp_apply_settings: coefficient addresses not resolved\n");
		return STATUS_UNSUCCESSFUL;
	}

	if (pDevice->settings_count == 0 || pDevice->settings_count > CS35L41_MAX_SETTINGS) {
		Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
			"Invalid settings count (%u) for UID %d\n", pDevice->settings_count, pDevice->UID);
		return STATUS_UNSUCCESSFUL;
	}

	for (UINT32 i = 0; i < pDevice->settings_count; i++) {
		settings_be[i] = _byteswap_ulong((UINT32)pDevice->settings[i]);
	}

	status = cs35l41_reg_bulk_write(pDevice,
		addrs->addr[CSPL_COEFF_CSPL_UPDATE_PARAMS],
		(UINT8 *)settings_be,
		pDevice->settings_count * sizeof(UINT32));
	if (!NT_SUCCESS(status)) {
		Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
			"cs35l41_dsp_apply_settings: bulk write failed: 0x%x\n", status);
		return status;
	}

	status = cs35l41_reg_read(pDevice, addrs->addr[CSPL_COEFF_CSPL_UPDATE_PARAMS], &readback);
	if (!NT_SUCCESS(status) ||
		(readback & 0x00FFFFFF) != ((UINT32)pDevice->settings[0] & 0x00FFFFFF)) {
		Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
			"cs35l41_dsp_apply_settings: readback mismatch (got 0x%08x, expected 0x%08x)\n",
			readback, (UINT32)pDevice->settings[0] & 0x00FFFFFF);
		return STATUS_IO_DEVICE_ERROR;
	}

	status = cs35l41_reg_write(pDevice, addrs->addr[CSPL_COEFF_CSPL_COMMAND], CSPL_CMD_UPDATE_PARAM);
	if (!NT_SUCCESS(status)) {
		Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
			"cs35l41_dsp_apply_settings: failed to write CSPL_COMMAND: 0x%x\n", status);
		return status;
	}

	for (int i = 0; i < 5; i++) {
		status = cs35l41_reg_read(pDevice, addrs->addr[CSPL_COEFF_CSPL_STATE], &st_ctl);
		if (NT_SUCCESS(status) && st_ctl == CSPL_ST_RUNNING) {
			Cs35l41Print(DEBUG_LEVEL_VERBOSE, DBG_INIT,
				"CSPL STATE == RUNNING (%u attempt)\n", i);
			fw_running = TRUE;
			break;
		}
		udelay(100);
	}

	if (!fw_running) {
		Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
			"CSPL_STATE (%u) is not running\n", st_ctl);
		return STATUS_UNSUCCESSFUL;
	}

	return STATUS_SUCCESS;
}

NTSTATUS cs35l41_dsp_init(PCS35L41_CONTEXT pDevice) {
	NTSTATUS status = STATUS_SUCCESS;

	status = cs35l41_write_fs_errata(pDevice);
	if (!NT_SUCCESS(status))
		return status;

	status = wm_adsp_power_up(pDevice);
	if (!NT_SUCCESS(status))
		return status;

    cs35l41_reg_write(pDevice, CS35L41_DSP1_RX5_SRC, CS35L41_INPUT_SRC_VPMON);
	cs35l41_reg_write(pDevice, CS35L41_DSP1_RX6_SRC, CS35L41_INPUT_SRC_CLASSH);
	cs35l41_reg_write(pDevice, CS35L41_DSP1_RX7_SRC, CS35L41_INPUT_SRC_TEMPMON);
	cs35l41_reg_write(pDevice, CS35L41_DSP1_RX8_SRC, CS35L41_INPUT_SRC_RSVD);

	return status;
}

NTSTATUS cs35l41_dsp_run(PCS35L41_CONTEXT pDevice) {
    NTSTATUS status = STATUS_SUCCESS;
    UINT32 halo_state = 0xDEAD;
    
	if (!pDevice->dsp.booted) {
		Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
			"cs35l41_dsp_run: DSP not booted\n");
		status = STATUS_UNSUCCESSFUL;
		goto err;
	}

	Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
		"cs35l41_dsp_run: configuring MPU\n");
    status = cs_dsp_halo_configure_mpu(pDevice, 0xFFFFFFFF);
    if (!NT_SUCCESS(status)) {
        Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
            "cs35l41_dsp_run: MPU config failed 0x%x\n", status);
        goto err;
    }

	Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
		"cs35l41_dsp_run: starting core\n");
    status = cs_dsp_halo_start_core(pDevice);
    if (!NT_SUCCESS(status)) {
        Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
            "cs35l41_dsp_run: start_core failed 0x%x\n", status);
        goto err;
    }

    pDevice->dsp.running = TRUE;

	cs35l41_reg_read(pDevice, pDevice->dsp.coeff_addrs.addr[CSPL_COEFF_HALO_STATE], &halo_state);
	Cs35l41Print(DEBUG_LEVEL_ERROR, DBG_INIT,
		"cs35l41_dsp_run: HALO_STATE = 0x%x\n", halo_state);

	return STATUS_SUCCESS;

err:
    cs_dsp_halo_stop_core(pDevice);

    return status;
}
