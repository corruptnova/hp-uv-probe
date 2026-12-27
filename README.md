# hp-uv-probe

This asks the BIOS of an HP OMEN or Victus laptop if it supports CPU undervolting, and which core voltage offset it has stored right now.

It only reads. It sends the two requests Omen Gaming Hub sends before it offers undervolting, and prints the answers to the kernel log. The request that changes the offset isn't in the code.

The output helps to work out which boards could get BIOS undervolting in [OMEN Space](https://github.com/omenspace/omen-space).

## Before you run it

So far it has only been run on board 8BC2, a Victus 16-r0xxx with BIOS F.31. On any other board it stops unless you add `force=1`.

**Don't run it on AMD laptops. The same BIOS requests mean something else there.**

This is a kernel module, so read the code first if you don't trust it. It's one short file.

You need `make`, a compiler and the headers for your kernel. If Secure Boot is on, your kernel will probably refuse to load it because it isn't signed.

## Run it

```bash
git clone https://github.com/corruptnova/hp-uv-probe
cd hp-uv-probe
make
sudo insmod ./hp-uv-probe.ko force=1
sudo dmesg | grep hp_uv_probe
sudo rmmod hp_uv_probe
```

If `insmod` shows an error, the reason is usually in the `dmesg` output. In that case the module isn't loaded and you can skip `rmmod`.

## What the output means

This is from the 8BC2 laptop with a -135 mV undervolt:

```
hp_uv_probe: query 0x35 id 0 raw reply: 00 00 01 00 00 00 00 00 00 00 00 00 00 00 00 00
hp_uv_probe: BIOS undervolting: supported (status 1)
hp_uv_probe: query 0x36 id 3 raw reply: 00 03 00 00 87 00 00 01 f4 00 00 00 00 00 00 00
hp_uv_probe: core voltage offset: -135 mV (BIOS limit fields: 0 and 500)
```

`supported` means the BIOS says it can do it. It doesn't prove that an offset takes effect on your board, that needs a separate test.

`not offered` means the BIOS answered but doesn't offer undervolting.

`command not known to this BIOS` means your BIOS doesn't have this request at all.

## What to report

```bash
cat /sys/class/dmi/id/{board_name,product_name,bios_version}
grep -m1 "model name" /proc/cpuinfo
uname -r
```

Post that together with the `hp_uv_probe` lines. Don't post the full `dmesg`, it can contain serial numbers.

## License

GPL-2.0-only, see [LICENSE](LICENSE).
