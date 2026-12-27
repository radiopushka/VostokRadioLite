# VostokRadioLite

**FM/AM Broadcast Processor and Audio Maximizer for Edge Devices — tuned for Raspberry Pi.**

Authors:
- Evan Nikitin
- DeepSeek AI

~75% single-core utilization with the provided settings on a Raspberry Pi A+ Rev 1.1. Almost as loud as Orban, Optimod, and friends...

Designed for use with the [Raspberry Pi DAC+ module](https://www.raspberrypi.com/products/dac-plus/).

---

## Features

- **FM stereo MPX generation** (19 kHz pilot + 38 kHz DSB-SC stereo subcarrier)
- **AM transmitter mode** — disable MPX, cut off audio above the carrier bandwidth, and let the limiter ignore the treble bins
- **MPX decoding mode** — decode an incoming composite MPX signal back to L/R (useful for feeding a transmitter's MPX input from an already-encoded source, or for monitoring)
- **Lookahead FFT multiband limiter** with 45 frequency bins (1–16 kHz), per-bin EQ, per-bin attack/release, and per-bin thresholds
- **Stereo-linked limiting** — the stereo image is summed into the mono path for gain computation so the stereo image never collapses
- **Automatic Gain Control (AGC)** with attack/release, target level, and noise threshold
- **Bass boost** with a pre-limiter bass cut to protect poor transmitters
- **Baseband high-pass filter** on the composite (removes sub-audible rumble from the transmitted MPX)
- **Notch bank + 4-stage anti-alias low-pass** on the composite to keep the 19 kHz pilot and 38 kHz sidebands clean
- **Composite clipper** (with cleanup stage) for loudness
- **Dual-channel MPX output** — can drive one or both output channels, or decode MPX

---

## Initial Setup

- **Download:**
  ```sh
  git clone https://github.com/radiopushka/VostokRadioLite
  ```
- **Configuration:** `cd VostokRadioLite` and edit the `Makefile` — change `$(PI3_FLAGS)` to `$(PI_FLAGS)` if building for a Pi Zero or Zero 2W.
- **Compilation:** simply run `make`
- **Installation:** `cp ./vtkradio /usr/bin` (or wherever you prefer)
- **Configuration:** the audiocfg file has all configuration options. Pass it to `vtkradio`:
  ```sh
  vtkradio ./audiocfg
  ```
  It will print the active configuration at startup. The defaults are optimized for the Pi 3 A+ and above, as well as most professional FM transmitters.
- **Setup:** if your pilot is not exactly on 19 kHz, you may have to overclock/underclock and trim the DAC+ clock via `alsamixer` so the two oscillators are in sync.

---

## Configuration File Guide

> **The configuration file format expects no spaces between the key, the equals sign, and the value.**
> **Please follow the file format as specified — do not file bug reports if you are not sure the format is exactly correct.**

All sections are optional; omitted keys keep their compiled-in defaults.

### `[audio]` — Audio I/O and operating mode

```ini
[audio]
iface=default
oface=default
discard_samples=0
decode_MPX=0
am_transmitter=0
```

| Key | Description |
|---|---|
| `iface` | ALSA **recording** interface (input for real-time processing). |
| `oface` | ALSA **playback** interface (output to the DAC+/transmitter). |
| `discard_samples` | Sample-rate tuning. If the input rate is slightly fast, increase this value. Does **not** actually drop samples — it performs FIR resampling to compensate. |
| `decode_MPX` | `1` = decode an incoming composite MPX signal into L/R. Forces stereo output via the MPX decoder. |
| `am_transmitter` | `1` = AM transmitter mode. Disables MPX (pilot off, stereo subcarrier off) and applies the AM cutoff low-pass and per-bin bin masking. |

### `[MPX]` — Composite / stereo multiplex settings

```ini
[MPX]
pilot_amp=0.15
c1_mpx=1
c2_mpx=1
baseband_hpf_en=0
baseband_hpf_freq=700.0
am_cutoff=5000.0
```

| Key | Description |
|---|---|
| `pilot_amp` | Pilot tone amplitude as a fraction of full scale (0.15 ≈ 15%). |
| `c1_mpx` | `1` = send the composite to output channel 1, `0` = mute it. |
| `c2_mpx` | `1` = send the composite to output channel 2, `0` = mute it. |
| `baseband_hpf_en` | `1` = enable the baseband high-pass filter on the composite (removes DC / sub-audible rumble). |
| `baseband_hpf_freq` | Cutoff frequency (Hz) of the baseband high-pass filter. Internally `alpha = freq / 192000`. |
| `am_cutoff` | AM transmitter mode only: audio low-pass cutoff (Hz). Limiter bins and EQ above this frequency are zeroed. |

#### About `negmod` (from older configs)

`negmod` is accepted for backwards compatibility. It provides negative amplitude modulation of the pilot tone to compensate for sound cards / DACs whose output amplitude tracks the local power rail (the Pi DAC+ headphone amp does this, causing negative pilot tone modulation). Set it to a negative value for positive modulation. This is a DAC+ quirk — if your hardware doesn't exhibit it, leave it alone.

### `[limiter]` — Multiband limiter

```ini
[limiter]
pre_amp=0.7
lookahead=3
post_amp=1
limit=3.5e+9
ratio=0.4
basscut=220
```

| Key | Description |
|---|---|
| `pre_amp` | Pre-amp applied to the incoming audio **before** the AGC. |
| `lookahead` | Number of samples of lookahead used per FFT coefficient transition inside the limiter. |
| `post_amp` | Post-amp applied after the limiter, before the MPX section. |
| `limit` | Maximum sum of the amplitudes of all frequency bins in the limiter. |
| `ratio` | Multiband compressor ratio (applied inside `resamp_get_signal`). |
| `basscut` | Cuts bass **before** the limiter (Hz). Use for transmitters that cannot properly transmit bass. |

> **Bins:** the limiter always uses **45 bins** (the old 5/9/15/30/45 option list is retired — 45 is mandatory as of 2027). Higher bin counts reduce the "sound-through-a-tube" effect but cost more CPU.

### `[agc]` — Automatic Gain Control

```ini
[agc]
attack=0.06
release=0.004
target=6.2e+9
noise_th=4e+6
```

| Key | Description |
|---|---|
| `attack` | AGC attack coefficient. |
| `release` | AGC release coefficient. |
| `target` | AGC target level. Lower for Pi Zero (`~3e9`), higher for normal setups (`~6e9`). |
| `noise_th` | Noise threshold below which the AGC does not engage. |

### `[highpass]` — Pre-AGC high-pass filter

```ini
[highpass]
alpha=0.020417
```

| Key | Description |
|---|---|
| `alpha` | High-pass filter coefficient. Internally `nalpha = 1 - alpha`; the filter runs at the 48 kHz input rate. |

### `[bassboost]` — Bass boost

```ini
[bassboost]
boost=0.4
```

| Key | Description |
|---|---|
| `boost` | How much bass to add (0–1). Do **not** add too much bass if your transmitter has attenuated bass — this will make the rest of the audio sound distorted by the bass. |

### `[eq]` — Per-bin equalizer

```ini
[eq]
0=1
1=1
...
44=1
```

For each of the 45 limiter bins (1–16 kHz), set the bin's relative presence in the audio. `0` mutes the bin. Keys are `0` through `44`.

### `[release]` — Per-bin limiter release

```ini
[release]
0=0.0001
1=0.0001
...
44=0.0001
```

The limiter uses a special attack method, but setting release values low can help with frequencies that sound too clipped. Keys `0`–`44`.

### `[attack]` — Per-bin limiter attack

```ini
[attack]
0=0.5
1=0.5
...
44=0.5
```

Per-bin attack coefficients. Values are typically in the 0.999…–0.999999… range. Keys `0`–`44`.

### `[threshold]` — Per-bin limiter thresholds

```ini
[threshold]
0=1e+2
...
15=6e+9
16=7e+9
17=10e+9
...
44=0.0
```

Per-bin threshold. Bins set to `0` are effectively muted (used to mask out the top bins above the audio band). Keys `0`–`44`.

---

## Operating Modes

### FM stereo transmitter mode (default)

Set `am_transmitter=0`, `decode_MPX=0`, and give `pilot_amp` a value > 0. The processor builds a full stereo MPX (19 kHz pilot + 38 kHz L−R sidebands + L+R baseband) and outputs it on `oface`.

### AM transmitter mode

Set `am_transmitter=1` and choose `am_cutoff`. The pilot and stereo subcarrier are disabled, audio above `am_cutoff` is filtered out (both by the 4-stage low-pass and by zeroing the corresponding limiter bins), and the baseband high-pass is typically left off.

### MPX decoding mode

Set `decode_MPX=1` and feed a composite MPX signal into `iface`. The decoder recovers L/R and outputs them on `oface` (channel order: R then L in the output buffer).

---

## System Requirements

- **Raspberry Pi Zero W V1.1 minimum** — **Raspberry Pi Zero 2 W recommended** (for scp / file transfer and headroom).
- **Alpine Linux** for the Pi Zero W V1 (near-100% resource usage).
- **The DAC+ module** referenced in the title.
- **An FM transmitter** with a flat frequency response from 0 Hz to ~57 kHz. Poor bass response is survivable, but not recommended.

---

## Misc

<img width="1919" height="1168" alt="Screenshot 1" src="https://github.com/user-attachments/assets/d9846342-faba-4771-b892-647e62fb674f" />
<img width="1919" height="1116" alt="Screenshot 2" src="https://github.com/user-attachments/assets/12fd80c2-089a-46c9-bfd1-91bc4b9dd99a" />

## Video

https://youtu.be/JOmtsO-myVg?si=u7Xn-yfBd7oQSrS0

---

## Changelog highlights (since the original README)

- **AM transmitter mode** (`am_transmitter`, `am_cutoff`)
- **MPX decoding mode** (`decode_MPX`)
- **Baseband high-pass filter** (`baseband_hpf_en`, `baseband_hpf_freq`)
- **Per-bin `attack` and `threshold` sections** in addition to `release`
- **Multiband compressor ratio** (`ratio` under `[limiter]`)
- **`[highpass]` section** for the pre-AGC high-pass filter
- **45-bin limiter is now mandatory** — the 5/9/15/30/45 bin option list is retired
- Sample-rate tuning via `discard_samples` documented as FIR resampling (not dropping)
