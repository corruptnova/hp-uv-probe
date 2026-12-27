# hp-uv-probe

This asks the BIOS of an HP OMEN or Victus laptop if it supports CPU undervolting, and which core voltage offset it has stored right now.

It only reads. It sends the two requests Omen Gaming Hub sends before it offers undervolting, and prints the answers to the kernel log. The request that changes the offset isn't in the code.

The output helps to work out which boards could get BIOS undervolting in [OMEN Space](https://github.com/omenspace/omen-space).

## Before you run it

So far it has only been run on board 8BC2, a Victus 16-r0xxx with BIOS F.31. On any other board it stops unless you add `force=1`.

**Don't run it on AMD laptops. The same BIOS requests mean something else there.**

This is a kernel module, so read the code first if you don't trust it. It's one short file.

If Secure Boot is on, your kernel will probably refuse to load it because it isn't signed. It's often on with Ubuntu and Fedora.

**If you also have Windows, save your BitLocker recovery key before you turn Secure Boot off.** Many laptops have their drive encrypted without the owner knowing, and Windows can ask for that key after the change. Without it you can't get into Windows or your files. You can look it up at https://aka.ms/myrecoverykey if it's saved in your Microsoft account. The same can happen when you turn Secure Boot back on.

## Install what it needs

You need `git`, `make`, a compiler and the headers for the kernel you're running. `msr-tools` is only for the test further down.

Arch and CachyOS. The headers have to match your kernel, so if you use the `linux-cachyos` kernel, install `linux-cachyos-headers` instead of `linux-headers`:

```bash
sudo pacman -S --needed git base-devel linux-headers msr-tools
```

Debian, Ubuntu and Mint:

```bash
sudo apt install git build-essential linux-headers-$(uname -r) msr-tools
```

Fedora:

```bash
sudo dnf install git gcc make kernel-devel-$(uname -r) msr-tools
```

If your kernel was built with Clang, like many CachyOS kernels, you also need `clang`, `llvm` and `lld`.

Bazzite, Silverblue and NixOS don't install kernel headers the usual way, so these steps won't work there as written.

I've only run this on CachyOS. If something is different on your distro, please say so in your report.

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

If you don't get `supported`, skip the test and go to [what to report](#what-to-report).

## Check that an offset takes effect

The probe shows what the BIOS has stored, not what the CPU is running with. This test compares the two. Only do it if the probe says `supported`.

You need `msr-tools` for this. Secure Boot may block the commands below.

### Step 1: check the lock

```bash
sudo modprobe msr
sudo rdmsr -f 20:20 0x194
```

`1` means the normal voltage control is locked, so carry on. `0` means it isn't locked. Stop here and try the normal undervolt in OMEN Space first, you probably don't need this.

### Step 2: have an undervolt to check

#### If you already have an undervolt

If you set it in Omen Gaming Hub and have rebooted since, keep it as it is. You don't need Windows or a new offset. Do step 1 if you haven't yet, then go to step 3.

#### If you don't have one

This part needs Windows with Omen Gaming Hub, and it stores an undervolt in the BIOS. If you don't have Windows, or Omen Gaming Hub has no undervolt option, stop here and say so in your report.

Set a core undervolt of -50 mV in Omen Gaming Hub and let it reboot. Don't go for your best value here. The BIOS applies it at every boot, and a value that is too low can stop the laptop from starting.

On 8BC2, loading the defaults in the BIOS setup also cleared the undervolt. That hasn't been checked on other boards, and it only helps if the laptop still gets as far as the BIOS setup.

### Step 3: compare the two values

On Linux, run the probe again for the stored value. You don't need `make` again unless your kernel was updated. Then ask the CPU what it's running with:

```bash
sudo modprobe msr
sudo wrmsr -p 0 0x150 0x8000001000000000
sudo rdmsr -p 0 0x150
```

The `wrmsr` line only asks for the current offset, it doesn't change it. The `rdmsr` line shows the answer. For -50 mV that's `f9a00000`.

If you have another offset, this turns the answer into mV. Put yours in place of `ee800000`, which gives -137:

```bash
python3 -c 'print(round(((0xee800000>>21)-2048)/1.024))'
```

If `rdmsr` shows `0` the CPU has no offset, so there's nothing to convert.

| Probe | CPU | Meaning |
|---|---|---|
| Your offset | The same | It works |
| Your offset | `0` or something else | Reboot and check again. If it stays like that, the BIOS doesn't apply it |
| 0 mV | `0` | Omen Gaming Hub didn't store it this way |
| 0 mV | Your offset | It wasn't set through this BIOS setting, so it doesn't count for this |

### Step 4: set it back

If you set -50 mV for this test, set it back to 0 in Omen Gaming Hub, unless you want to keep it. If you already had an undervolt, there's nothing to undo.

## What to report

```bash
cat /sys/class/dmi/id/{board_name,product_name,bios_version}
grep -m1 "model name" /proc/cpuinfo
uname -r
```

Post that together with the `hp_uv_probe` lines, and say which distro you use and if Secure Boot is on or off.

If you did the test, add the offset, where you set it, if you've rebooted since, the `hp_uv_probe` lines from step 3 and the output of both `rdmsr` commands. If you had to stop early, say at which step and why.

Don't post the full `dmesg`, it can contain serial numbers.

## License

GPL-2.0-only, see [LICENSE](LICENSE).
