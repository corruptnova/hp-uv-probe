// SPDX-License-Identifier: GPL-2.0-only
/*
 * hp-uv-probe - ask an HP OMEN/Victus BIOS about its CPU core undervolt.
 *
 * READ ONLY.  Sends the two queries Omen Gaming Hub sends before it offers
 * undervolting, prints the answers to the kernel log, and does nothing else:
 *
 *   command 0x20008, type 0x35: is BIOS undervolting supported?
 *   command 0x20008, type 0x36: current core voltage offset and its limits
 *
 * The command that changes the offset is deliberately not implemented.
 *
 * With scan=1 it also reads (type 0x36) setting IDs that Omen Gaming Hub never
 * uses, to see whether one of them is a second voltage offset such as the cache.
 *
 *   make
 *   sudo insmod ./hp-uv-probe.ko
 *   sudo dmesg | grep hp_uv_probe
 *   sudo rmmod hp_uv_probe
 */

#define pr_fmt(fmt) KBUILD_MODNAME ": " fmt

#include <linux/acpi.h>
#include <linux/dmi.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/slab.h>
#if __has_include(<linux/unaligned.h>)
#include <linux/unaligned.h>
#else	/* before Linux 6.12 */
#include <asm/unaligned.h>
#endif

#define HP_BIOS_GUID		"5FB7F034-2C63-45E9-BE91-3D44E2C707E4"
#define HP_SIGNATURE		0x55434553	/* "SECU" */
#define HP_CMD_GAMING		0x20008
#define HP_METHOD_OUT_128	3		/* WMI method returning 128 bytes */
#define HP_INPUT_SIZE		512		/* same padding as hp-wmi */
#define HP_ID_CORE_VOLTAGE	3

enum hp_uv_query {
	HP_UV_QUERY_SUPPORT	= 0x35,
	HP_UV_QUERY_GET		= 0x36,
};

struct hp_bios_args {
	__le32 signature;
	__le32 command;
	__le32 type;
	__le32 datasize;
	u8 data[HP_INPUT_SIZE - 16];
};

struct hp_bios_return {
	__le32 signature;
	__le32 code;
	u8 data[];
};

static bool scan;
module_param(scan, bool, 0);
MODULE_PARM_DESC(scan, "Also read the setting IDs Omen Gaming Hub does not use");

static bool force;
module_param(force, bool, 0);
MODULE_PARM_DESC(force, "Run on boards other than 8BC2");

/* Exported by the DKMS hp-wmi; looked up at runtime because stock lacks it. */
extern struct mutex hp_wmi_mutex;

/* Send one query and copy the first @len bytes of the BIOS's reply to @out. */
static int hp_uv_read(enum hp_uv_query type, u16 id, u8 *out, size_t len)
{
	struct acpi_buffer output = { ACPI_ALLOCATE_BUFFER, NULL };
	struct acpi_buffer input;
	struct hp_bios_return *ret;
	struct hp_bios_args *args;
	union acpi_object *obj;
	struct mutex *lock;
	acpi_status status;
	int err = 0;

	args = kzalloc(sizeof(*args), GFP_KERNEL);
	if (!args)
		return -ENOMEM;

	args->signature = cpu_to_le32(HP_SIGNATURE);
	args->command = cpu_to_le32(HP_CMD_GAMING);
	args->type = cpu_to_le32(type);
	args->datasize = cpu_to_le32(4);
	put_unaligned_be16(id, args->data);

	input.length = sizeof(*args);
	input.pointer = args;

	lock = symbol_get(hp_wmi_mutex);
	if (lock)
		mutex_lock(lock);
	status = wmi_evaluate_method(HP_BIOS_GUID, 0, HP_METHOD_OUT_128,
				     &input, &output);
	if (lock) {
		mutex_unlock(lock);
		symbol_put(hp_wmi_mutex);
	}
	kfree(args);

	if (ACPI_FAILURE(status)) {
		pr_err("query 0x%x id %u: ACPI error %s\n", type, id,
		       acpi_format_exception(status));
		return -EIO;
	}

	obj = output.pointer;
	if (!obj || obj->type != ACPI_TYPE_BUFFER ||
	    obj->buffer.length < sizeof(*ret)) {
		pr_err("query 0x%x id %u: malformed reply\n", type, id);
		err = -EPROTO;
		goto out;
	}

	ret = (struct hp_bios_return *)obj->buffer.pointer;
	if (ret->code) {
		pr_err("query 0x%x id %u: BIOS returned error 0x%x%s\n", type, id,
		       le32_to_cpu(ret->code),
		       le32_to_cpu(ret->code) == 3 || le32_to_cpu(ret->code) == 4 ?
		       " (command not known to this BIOS)" : "");
		err = -EOPNOTSUPP;
		goto out;
	}

	if (obj->buffer.length < sizeof(*ret) + len) {
		pr_err("query 0x%x id %u: reply too short (%u bytes)\n", type, id,
		       obj->buffer.length);
		err = -EPROTO;
		goto out;
	}

	memcpy(out, ret->data, len);
	pr_info("query 0x%x id %u raw reply: %*ph\n", type, id, (int)len, out);
out:
	kfree(output.pointer);
	return err;
}

/*
 * Known IDs: 0 core ratio, 1 cache ratio, 3 core voltage offset, 4-7 and 9-12
 * per-core ratios.  0xff should not exist: it shows what "no such ID" looks like.
 */
static void __init hp_uv_scan(const u8 *core)
{
	static const u16 ids[] __initconst = { 2, 8, 13, 14, 15 };
	bool answers_anything;
	u8 r[16];
	int i;

	/* A voltage offset should report the same limits as the core offset. */
	answers_anything = !hp_uv_read(HP_UV_QUERY_GET, 0xff, r, sizeof(r)) &&
			   !memcmp(&r[5], &core[5], 4);
	if (answers_anything || !memchr_inv(&core[5], 0, 4))
		pr_warn("this BIOS answers unknown IDs like real ones: results below prove nothing\n");

	for (i = 0; i < ARRAY_SIZE(ids); i++) {
		if (hp_uv_read(HP_UV_QUERY_GET, ids[i], r, sizeof(r)))
			continue;
		pr_info("id %u: %s\n", ids[i],
			memcmp(&r[5], &core[5], 4) ?
			"does not look like a voltage offset" :
			"same limits as the core offset, POSSIBLE VOLTAGE OFFSET");
	}
}

static int __init hp_uv_probe_init(void)
{
	const char *board = dmi_get_system_info(DMI_BOARD_NAME);
	u8 r[16];
	int err, offset;

	if (!force && (!board || strcmp(board, "8BC2"))) {
		pr_err("board %s is not 8BC2; use force=1 to query it anyway\n",
		       board ?: "(unknown)");
		return -ENODEV;
	}

	if (!wmi_has_guid(HP_BIOS_GUID)) {
		pr_err("HP BIOS WMI interface not found\n");
		return -ENODEV;
	}

	err = hp_uv_read(HP_UV_QUERY_SUPPORT, 0, r, sizeof(r));
	if (err)
		return err;

	/* Omen Gaming Hub only shows undervolting when this byte is 1. */
	pr_info("BIOS undervolting: %s (status %u)\n",
		r[2] == 1 ? "supported" : "not offered", r[2]);
	if (r[2] != 1)
		return 0;

	err = hp_uv_read(HP_UV_QUERY_GET, HP_ID_CORE_VOLTAGE, r, sizeof(r));
	if (err)
		return err;

	/*
	 * [2] sign, 0 = negative; [3..4] offset in mV.  [5..6] and [7..8] are
	 * limits whose sign the reply does not give: 8BC2 returns 0 and 500.
	 */
	offset = get_unaligned_be16(&r[3]);
	if (r[2] == 0)
		offset = -offset;
	pr_info("core voltage offset: %d mV (BIOS limit fields: %u and %u)\n",
		offset, get_unaligned_be16(&r[5]), get_unaligned_be16(&r[7]));

	if (scan)
		hp_uv_scan(r);
	return 0;
}

static void __exit hp_uv_probe_exit(void)
{
}

module_init(hp_uv_probe_init);
module_exit(hp_uv_probe_exit);

MODULE_DESCRIPTION("Read-only query of the HP BIOS CPU undervolt setting");
MODULE_LICENSE("GPL");
