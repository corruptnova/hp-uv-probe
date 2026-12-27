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

`supported` means the BIOS says it can do it. It doesn't prove that an offset takes effect on your board. For that, see [the test below](#check-that-an-offset-takes-effect).

`not offered` means the BIOS answered but doesn't offer undervolting.

`command not known to this BIOS` means your BIOS doesn't have this request at all.

## Check that an offset takes effect

The probe shows what the BIOS has stored, not what the CPU is running with. This test checks both. It stores an undervolt, so only do it if the probe says `supported`.

If you already have an undervolt from Omen Gaming Hub, go to [the part for that](#if-you-already-have-an-undervolt). You don't need to set a new one.

You need Windows with Omen Gaming Hub, and `msr-tools` on Linux. If you don't have Windows, or Omen Gaming Hub has no undervolt option, stop here and say so in your report. Secure Boot may block the commands below.

First check on Linux that the normal voltage control is locked:

```bash
sudo modprobe msr
sudo rdmsr -f 20:20 0x194
```

`1` means locked, so carry on. `0` means not locked. Try the normal undervolt in OMEN Space first, you probably don't need this.

Then set a core undervolt of -50 mV in Omen Gaming Hub and let it reboot. Don't go for your best value here. The BIOS applies it at every boot, and a value that is too low can stop the laptop from starting.

Boot Linux and run the probe again. It should show about -50 mV. Then ask the CPU:

```bash
sudo modprobe msr
sudo wrmsr -p 0 0x150 0x8000001000000000
sudo rdmsr -p 0 0x150
```

The `wrmsr` line only asks for the current offset, it doesn't change it. The `rdmsr` line shows the answer.

| Probe | `rdmsr` | Meaning |
|---|---|---|
| -50 mV | `f9a00000` | It works |
| -50 mV | `0` | Stored, but the CPU doesn't use it |
| 0 mV | `0` | Omen Gaming Hub didn't store it this way |

Set it back to 0 in Omen Gaming Hub when you're done, unless you want to keep it.

On 8BC2, loading the defaults in the BIOS setup also cleared the undervolt. That hasn't been checked on other boards, and it only helps if the laptop still gets as far as the BIOS setup.

### If you already have an undervolt

You don't need Windows or a new offset for this. If you set it in Omen Gaming Hub and have rebooted since, it's already there to check. You only need `msr-tools`.

Do the lock check above first. It has to show `1`, otherwise another tool could have set the offset.

Then run the probe, and the `wrmsr` and `rdmsr` commands above. This turns the `rdmsr` value into mV, put yours in place of `ee800000`:

```bash
python3 -c 'print(round(((0xee800000>>21)-2048)/1.024))'
```

For `ee800000` it prints -137. If `rdmsr` shows `0` there's no offset, so there's nothing to convert.

| Probe | CPU | Meaning |
|---|---|---|
| Your offset | The same | It works, you don't have to change anything |
| Your offset | `0` or something else | Reboot and check again. If it stays like that, the BIOS doesn't apply it |
| 0 mV | Your offset | Another tool set it, so it doesn't count for this |

## What to report

```bash
cat /sys/class/dmi/id/{board_name,product_name,bios_version}
grep -m1 "model name" /proc/cpuinfo
uname -r
```

Post that together with the `hp_uv_probe` lines. If you did the test, add the offset you set, the `hp_uv_probe` lines from after the reboot and the output of both `rdmsr` commands. If you already had an undervolt, also say where you set it and if you've rebooted since. Don't post the full `dmesg`, it can contain serial numbers.

## License

GPL-2.0-only, see [LICENSE](LICENSE).
