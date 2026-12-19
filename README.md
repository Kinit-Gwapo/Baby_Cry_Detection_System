<div align="center">

![Baby Cry Detection System: local inference and remote crying alerts](docs/assets/readme-banner.svg)

# Baby Cry Detection System

On-device baby-cry classification and remote status monitoring on a classic ESP32

[![ESP32 classic](https://img.shields.io/badge/ESP32-Classic-252525?style=flat-square)](ESP32_Firmware/platformio.ini) [![ESP-IDF](https://img.shields.io/badge/ESP--IDF-6.1.x-454545?style=flat-square)](ESP32_Firmware/src/idf_component.yml) [![PlatformIO](https://img.shields.io/badge/Build-PlatformIO-353535?style=flat-square)](#building-the-project)

[![Edge Impulse](https://img.shields.io/badge/Inference-Edge_Impulse-454545?style=flat-square)](#edge-impulse-model) [![ESP RainMaker](https://img.shields.io/badge/Alerts-ESP_RainMaker-353535?style=flat-square)](#classification-logic) [![No PSRAM](https://img.shields.io/badge/PSRAM-Not_required-252525?style=flat-square)](#memory-requirements)

[Overview](#project-overview) · [Architecture](#system-architecture) · [Hardware](#hardware--simulated-components) · [Setup](#getting-started) · [Tests](#unit-testing) · [Analysis](#static-code-analysis) · [Demo](#video-demonstration)

</div>

> This version targets a classic ESP32 with **4 MB of SPI flash and no PSRAM**, replacing the original ESP32-S3 N16R8. Results below are retained from the previous project documentation; they were not rerun for this documentation update. The current checkout does not include the previously described native unit-test suite.

## Project Overview

The device captures one-second audio windows from an INMP441 microphone using the native ESP-IDF I²S driver. An existing Edge Impulse model classifies each window as `crying` or `noise` without cloud inference. ESP RainMaker provides remote status and alerts.

## Features

| Capability | What it does |
| --- | --- |
| Local audio classification | Runs an INT8 Edge Impulse model on the ESP32 without cloud inference. |
| Digital microphone input | Captures one-second mono windows from an INMP441 over native ESP-IDF I²S. |
| Crying-state detection | Accepts crying when confidence is at least 60% and exceeds the noise score. |
| Remote monitoring | Reports the read-only **Baby crying** state through ESP RainMaker. |
| Change-triggered alerts | Raises a RainMaker alert when the classification changes to crying. |
| Operation without PSRAM | Uses segmented PCM storage and pauses capture during inference. |
| Runtime diagnostics | Prints classification confidence and internal heap statistics. |

## Learning Objectives

- Deployment of a pretrained audio model on a memory-constrained microcontroller.
- Assessment of RAM requirements for audio capture, DSP, inference, FreeRTOS and networking.
- Integration of native I²S, Edge Impulse and ESP RainMaker.

## System Architecture

```mermaid
flowchart TD
    mic["INMP441 microphone"] -->|I²S receive| capture["Capture: 256 stereo frames per read"]
    capture --> pcm["One-second mono PCM window"]
    pcm --> stop["Pause I²S"]
    stop --> dsp["Edge Impulse spectrogram"]
    dsp --> model["INT8 neural network classifier"]
    model --> log["Log crying and noise confidence"]
    model --> decision{"Crying state changed?"}
    decision -->|Yes| callback["AppAudio callback"]
    callback --> rmaker["AppRmaker: report status and rising-edge alert"]
    decision -->|No| next["Next recording"]
    rmaker --> next
    next --> capture
```

<div align="center">

| Application class | Responsibility |
|---|---|
| `AppDriver` | NVS initialization and Wi-Fi provisioning or connection |
| `AppAudio` | I²S capture, inference and crying-state detection |
| `AppRmaker` | RainMaker node, parameter updates and alerts |
| `AppMem` | Internal heap monitoring |

The callback passed to `AppAudio` in `main.cpp` connects audio detection to `AppRmaker::update()` without coupling the two classes.

</div>

### Startup Sequence

1. NVS and the network component are initialized.
2. ESP RainMaker is initialized and started.
3. Wi-Fi provisioning or connection takes place.
4. Once network startup returns successfully, the first memory report is printed and the audio worker is initialized and started.
5. A second memory report is printed, followed by periodic reports every five seconds.

Application audio and heap reporting remain inactive during initial provisioning. Network startup does not explicitly wait for MQTT, so its connection can overlap audio capture.

### Edge Impulse Model

<div align="center">

The model is compiled into the firmware from `tflite-model/`; no runtime download or separate model partition is required.

| Item | Value |
|---|---|
| Original model | [Baby-cry-detector by Mandy Madongyi](https://studio.edgeimpulse.com/public/92154/latest) |
| Labels | `crying` (index 0), `noise` (index 1) |
| Audio input | 16,000 mono samples at 16 kHz (1 second) |
| Preprocessing | Spectrogram: 0.02 s frame length, 0.01 s stride, FFT length 128, noise floor -52 dB |
| Model input size | 6,435 features |
| Classifier | Keras classification, INT8 quantized, EON Compiler |
| Reported tensor arena size (model metadata) | 36,851 bytes |
| Edge Impulse Studio export | 1.98.2 |
| Confidence threshold | 0.6 (`EI_CLASSIFIER_THRESHOLD`) |
| Performance calibration | Disabled |
| Inference method | Full-window classification (`run_classifier()`) |

The four 4,000-sample slices defined in the metadata are unused in regular inference.

</div>

### Model Performance

<div align="center">

The original model was cloned without retraining. Its reported training and accuracy figures are:

| Item | Value |
|---|---|
| Original training data | 846 one-second samples (14 min 6 s) |
| Original float32 accuracy | 93.2% validation, 93.0% test |
| INT8 accuracy shown in Edge Impulse Studio | 93.01% |

Edge Impulse Studio estimates for the **Espressif ESP-EYE (ESP32 at 240 MHz)**, using EON and INT8:

| Metric | Spectrogram | NN classifier | Total |
|---|---:|---:|---:|
| Latency | 208 ms | 71 ms | 279 ms |
| RAM | 27.8 KB | 30.7 KB | 30.7 KB |
| Flash | — | 62.2 KB | — |

</div>

These are Studio estimates for the selected impulse, not the total memory or latency of the application. The actual ESP32 boot log reports a CPU frequency of 160 MHz. The first successful full-window inference in the preliminary hardware log took 371 ms.

## Hardware / Simulated Components

### Hardware

<div align="center">

| Part | Notes |
|---|---|
| Classic ESP32 development board | 4 MB SPI flash, DIO mode at 40 MHz; no PSRAM; tested at 160 MHz |
| INMP441 microphone | Digital I²S microphone, powered at 3.3 V |

The PlatformIO board definition is `esp32dev`. The project uses physical hardware; this checkout has no full-board simulator configuration.

</div>

### Software Requirements

<div align="center">

| Item | Version or configuration |
|---|---|
| Build tool | PlatformIO |
| Platform | `espressif32@8.0.0` |
| Framework | ESP-IDF 6.1.0 (manifest constraint: `>=6.1,<6.2`) |
| Language | C++ |
| Microphone driver | Native ESP-IDF I²S standard-mode API (`driver/i2s_std.h`) |
| FreeRTOS | Included in ESP-IDF |
| ESP RainMaker | `espressif/esp_rainmaker: "*"` |
| RainMaker network | `espressif/rmaker_app_network: "^1.5.1"` |
| DSP acceleration | `espressif/esp-dsp: "^1.8.2"` and ESP-NN |
| QR code | `espressif/qrcode: "^0.2.0"` |
| Edge Impulse SDK | Local C++ library export, Studio 1.98.2 |

</div>

Versions are dependency constraints from `src/idf_component.yml`; resolved versions are recorded in `dependencies.lock`, when present. ESP-SR and external microphone drivers are no longer required.

## Pin Configuration

<div align="center">

The pins are defined directly in `AppAudio.hpp`, not in `sdkconfig.defaults`.

| INMP441 pin | ESP32 connection |
|---|---|
| SCK (BCLK) | GPIO 4 |
| WS (LRCLK) | GPIO 16 |
| SD (DATA) | GPIO 2 |
| L/R | GND (left channel) |
| VDD | 3.3 V |
| GND | GND |

</div>

The ESP32 supplies both I²S clocks; no output or external master clock is configured. GPIO 2 is a strapping pin, so external wiring can affect boot or flashing.

<div align="center">

<img width="516" height="846" alt="Circuit Diagram - Classic ESP32" src="https://github.com/user-attachments/assets/c4e8f9bd-0ae6-4c02-9527-110f7df17da1" />

</div>

### Audio Settings

<div align="center">

| Setting | Value |
|---|---|
| I²S controller | `I2S_NUM_0`, master, receive only |
| Sample rate | 16,000 Hz |
| Format | Philips I²S, stereo, 32-bit slots |
| Channel used for classification | Left |
| I²S frames per read | 256 |
| Read buffer | 512 signed 32-bit slot samples (2,048 bytes) |
| DMA descriptors | 4 |
| Samples per model window | 16,000 signed 16-bit mono samples |
| PCM storage | Eight allocations of 2,000 samples (4,000 bytes each) |

</div>

The firmware extracts the left slot, shifts the 32-bit samples right by 16 bits and converts PCM to floats only when requested by the Edge Impulse signal callback.

Microphone startup discards 17 read blocks initially and two after a successful capture cycle to allow clock stabilization.

## FreeRTOS Architecture

`app_main()` initializes networking and RainMaker before starting the audio worker. That worker captures a window, disables I²S, runs inference, and reports state changes through a callback. A separate ESP timer callback prints memory statistics every five seconds. ESP-IDF manages the networking and Bluetooth tasks.

## Task Design

| Application task | Core | Priority | Stack (bytes) | Job |
|---|---:|---:|---:|---|
| `audio` | 1 | 4 | 12,288 | Captures one window, pauses I²S, runs Edge Impulse inference, logs confidence and reports crying-state changes. |
| Memory timer callback | ESP timer task | — | Shared timer-task stack | Reports heap statistics every five seconds. |

ESP-IDF manages its own networking, Bluetooth and system tasks. The single audio worker disables I²S during inference, eliminating the need for additional application audio queues, AFE tasks and shared-buffer mutexes. The driver retains its DMA buffers and receive queue. Failed or incomplete reads and receive-queue overflows cause the current window to be discarded and retried.

### Classification Logic

```cpp
const float score = result.classification[0].value;
const bool next = score >= float(EI_CLASSIFIER_THRESHOLD) &&
                  score > result.classification[1].value;
```

The condition accepts crying only when its confidence is at least 60% and strictly greater than noise. Equal scores are rejected.

Both scores are printed after every successful inference. RainMaker receives updates to the read-only **Baby crying** parameter only when the state changes, with an alert when crying begins.

## Inter-Task Communication

| Mechanism | Producer / consumer | Purpose |
| --- | --- | --- |
| Application callback | `AppAudio` worker → `AppRmaker::update()` | Report a changed crying state directly from the audio worker. |
| `portMUX_TYPE` critical section | I²S overflow callback / audio worker | Protect the overflow counter shared with interrupt context. |
| Edge Impulse signal callback | Classifier / segmented PCM window | Read captured samples as floats without a second full window. |
| ESP-IDF network services | RainMaker / remote app | Provision Wi-Fi and transmit state reports and alerts. |

Capture and inference run sequentially in one worker, without an application audio queue. The I²S driver maintains its own DMA buffers and receive queue.

## State Machine

```mermaid
stateDiagram-v2
    [*] --> NotCrying: initial local state
    NotCrying --> Crying: crying score >= 0.6 and greater than noise
    Crying --> NotCrying: successful inference fails crying condition
    Crying --> Crying: crying condition remains true
    NotCrying --> NotCrying: crying condition remains false
```

*The local state changes only after successful inference. Failed captures are retried, and inference errors leave the previous state unchanged.*

Entering **Crying** reports `true` and raises an alert. Returning to **NotCrying** reports `false`. Repeated classifications in the same state do not trigger another callback. The RainMaker parameter starts at `false`; this does not establish that a window has already been classified.

## Repository Structure

```text
Baby_Cry_Detection_System/
├── README.md
├── docs/assets/           # README banner
├── edge-impulse-sdk/       # Edge Impulse SDK from the C++ export
├── tflite-model/           # Trained model sources
├── model-parameters/       # Model metadata and settings
└── ESP32_Firmware/
    ├── platformio.ini
    ├── CMakeLists.txt
    ├── sdkconfig.defaults
    ├── partition.csv
    ├── dependencies.lock   # Resolved component versions, if present
    ├── include/
    │   ├── AppAudio.hpp    # Native I²S and classification
    │   ├── AppDriver.hpp   # NVS and Wi-Fi provisioning
    │   ├── AppMem.hpp      # Internal heap monitoring
    │   └── AppRmaker.hpp   # RainMaker node, parameter, alerts
    ├── src/
    │   ├── main.cpp
    │   ├── CMakeLists.txt
    │   └── idf_component.yml
    ├── test/
    │   └── README          # PlatformIO test-directory guidance
    ├── managed_components/ # Generated during dependency resolution
    ├── sdkconfig.esp32dev  # Generated environment-specific configuration
    └── .pio/               # Generated build output
```

CMake checks for the three Edge Impulse directories at the repository root before compilation.

## Getting Started

Install PlatformIO Core, or use the PlatformIO extension in VS Code. Wire the microphone using the pin table above and connect the ESP32 with a USB data cable. Wi-Fi credentials are supplied during RainMaker provisioning.

Keep the firmware folder and all three Edge Impulse directories together. Open `ESP32_Firmware` as the PlatformIO project.

## Building the Project

The firmware is built from the `ESP32_Firmware` folder using PlatformIO:

```powershell
git clone https://github.com/Kinit-Gwapo/Baby_Cry_Detection_System.git
cd Baby_Cry_Detection_System/ESP32_Firmware
pio run -e esp32dev
pio run -e esp32dev -t upload
pio device monitor --baud 115200
```

An unprovisioned device is paired through the ESP RainMaker app using BLE and MAC-based proof of possession (`POP_TYPE_MAC`). The serial monitor displays the QR code when enabled by the network component, as well as audio confidence and heap statistics after provisioning.

RainMaker factory credentials should be preserved during firmware updates. Flashing the application differs from erasing the entire chip. The build embeds MQTT, claim-service and OTA server certificates; the OTA certificate alone does not enable OTA firmware updates.

### SDK Configuration

<div align="center">

| Setting | Value |
|---|---|
| SPI flash | 4 MB, DIO, 40 MHz |
| PSRAM | Disabled |
| Partition table | Custom (`partition.csv`) |
| Provisioning | BLE, provisioning-only mode |
| Bluetooth host | Bluedroid |
| BTC task stack | 8,192 bytes |
| RainMaker factory partition | `fctry` |

</div>

`sdkconfig.defaults` stores the required settings. The generated `sdkconfig.esp32dev` can be excluded from version control if the defaults reproduce the configuration. The dependency lockfile preserves resolved versions.

### Partition Table

<div align="center">

| Name | Type | Subtype | Offset | Size |
|---|---|---|---|---|
| `nvs` | data | nvs | `0x9000` | 24 KiB |
| `phy_init` | data | phy | `0xf000` | 4 KiB |
| `factory` | app | factory | `0x10000` | 4,008 KiB (`0x3ea000`) |
| `fctry` | data | nvs | `0x3fa000` | 24 KiB |

</div>

The `factory` partition holds the firmware and model, while `fctry` stores RainMaker factory data. The layout fills the 4 MiB flash and has no separate model or OTA app partition.

### Build Rules

- The firmware sources and the local Edge Impulse SDK and trained model are compiled with CMake.
- CMSIS files, selected TensorFlow Lite files, ESP-NN test files, chip-specific ESP-NN kernels for other ESP32 variants, and the bundled esp-dsp port are excluded.
- The external `espressif/esp-dsp` component provides DSP support. ESP-NN is enabled through `EI_CLASSIFIER_TFLITE_ENABLE_ESP_NN=1`.
- The application component is built with `-O3`, with selected warning settings and `-fno-if-conversion`.
- `gather.cc` is compiled with `-O0` as a workaround for an earlier Xtensa GCC internal compiler error.
- The current component CMake file explicitly requires `espressif__esp-dsp` and `espressif__rmaker_app_network`; the firmware uses the native ESP-IDF I²S driver, not an external microphone component.

Migration from the ESP32-S3 requires the classic ESP32 defaults and a clean build cache. Custom SDK settings should be backed up; managed components remain unmodified.

## Memory Requirements

### Earlier ESP32-S3 vs. Classic ESP32

<div align="center">

| Memory | Earlier ESP32-S3 (approx.) | Classic ESP32 (measured) |
|---|---:|---:|
| SPI flash capacity | 16 MB | 4 MB |
| External PSRAM capacity | 8 MB | None |
| PSRAM used | About 300 KB | 0 |
| Internal RAM used between inferences | About 200 KB | 206,288–206,308 bytes (about 201.5 KiB) |
| Internal RAM free between inferences | About 100 KB | 79,924–79,944 bytes (about 78.1 KiB) |

</div>

The ESP32-S3 values are approximate observations; the classic ESP32 values come from the functional verification log. The comparison measures the complete applications, not the model alone.

### Internal Heap on the Classic ESP32

<div align="center">

`AppMem` measures internal, byte-addressable heap memory using `MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT`.

| Metric | Observed result |
|---|---:|
| Total monitored internal heap | 286,232 bytes (279.5 KiB) |
| Typical free between inferences (later in test) | 79,924–79,944 bytes (about 78.1 KiB) |
| Typical used between inferences | 206,288–206,308 bytes (about 201.5 KiB) |
| Lowest periodically sampled free memory | 24,472 bytes (23.9 KiB) |
| Largest free block between inferences | 43,008 bytes (42 KiB) |
| Minimum free heap reported since boot | 16,340 bytes (16.0 KiB) |

</div>

In the earlier startup log, free heap was 183,980 bytes before audio initialization and 128,120 bytes immediately after audio startup. The boot log also listed an approximately 11 KiB IRAM heap region. The monitored heap is not a measurement of instruction RAM, total SRAM or model-only allocations.

### Audio Memory

<div align="center">

| Allocation | Size |
|---|---:|
| Single PCM window (8 × 4,000 bytes) | 32,000 bytes |
| I²S read buffer | 2,048 bytes |
| DMA payload (4 × 2,048 bytes) | 8,192 bytes |
| Audio task stack | 12,288 bytes |
| Subtotal | 54,528 bytes |

</div>

The subtotal excludes allocator overhead, DMA descriptors, driver structures, inference and networking allocations. Segmented PCM avoids a single contiguous 32,000-byte allocation.

### Memory Optimization

Continuous inference failed to allocate DSP matrices and the tensor arena because of limited contiguous RAM and competition with network startup. Regular inference avoids the continuous-feature buffer. Temporary allocations are released between inferences, with a largest free block of 43,008 bytes compared with 25,600 bytes during the earlier continuous-inference attempt.

SPI flash stores the firmware and read-only model data. Writable tensor arenas, DSP matrices, DMA buffers and task stacks still require RAM.

## Unit Testing

The previous README recorded **34 passing Unity 2.6.1 test cases** for sample conversion, segmented PCM access, read validation, threshold decisions, and state-change callbacks.

**That suite is absent from this checkout.** `ESP32_Firmware/test/` contains only the standard PlatformIO guidance file, `AppAudioUtils.hpp` is absent, and `platformio.ini` defines only the `esp32dev` environment. Audio logic currently resides directly in `AppAudio.hpp`. Consequently, `pio test -e native` is not a supported command for the current configuration.

The earlier result is a historical record, not a reproducible verification of this revision. Restoring tests that exercise production audio logic and adding a native environment remain future work. Microphone capture, model behavior, scheduling, memory use, and RainMaker delivery require hardware verification.

## Static Code Analysis

Cppcheck and Clang-Tidy analyze the application code through PlatformIO, excluding selected external SDK, model and managed-component paths.

```powershell
pio check -e esp32dev
```

### Previously Recorded Results

These results are retained from the earlier README and were not rerun for this update. The warnings reference `AppAudioUtils.hpp`, which is absent from this checkout, so the table does not establish the analysis status of this revision.

<div align="center">

| Tool | Status | High | Medium | Low | Duration |
|---|---|---:|---:|---:|---:|
| Cppcheck | PASSED | 0 | 0 | 0 | 38.514 s |
| Clang-Tidy | PASSED | 0 | 2 | 0 | 6.746 s |
| **Total** | **PASSED** | **0** | **2** | **0** | **45.260 s** |

</div>

Cppcheck reported no defects. Clang-Tidy reported two medium-severity warnings in `AppAudioUtils.hpp`:

```text
include/AppAudioUtils.hpp:17: [medium:warning] 3 adjacent parameters of 'valid_audio_read' of convertible types are easily swapped by mistake [bugprone-easily-swappable-parameters]

include/AppAudioUtils.hpp:50: [medium:warning] 2 adjacent parameters of 'read_samples' of similar type ('size_t') are easily swapped by mistake [bugprone-easily-swappable-parameters]
```

Both historical warnings concern potentially swappable arguments rather than confirmed incorrect calls. Their referenced helper and related unit tests are absent from this checkout.

## Functional Verification

The classic ESP32 was tested using white noise, crowd noise and two different baby-cry recordings. Both cry recordings were tested at distances ranging from directly in front of the microphone to 360 cm (3.6 m).

### Sound Tests

<div align="center">

| Test | Expected result | Observed result |
|---|---|---|
| White noise | Classified as noise | Mixed results; noise rejection was inconsistent |
| Crowd noise | Classified as noise | Good noise rejection |
| First baby-cry recording (direct to 3.6 m) | Classified as crying | Acceptable detection |
| Second baby-cry recording (direct to 3.6 m) | Classified as crying | Very good detection |

</div>

Detection performance varied between recordings. The second cry recording produced better results than the first, while white noise was not consistently rejected. The observations are qualitative; detection rates at each distance were not measured.

### Runtime Results

The functional verification serial log covered approximately 10 minutes and 48 seconds between the first and last recorded inference.

<div align="center">

| Metric | Observed result |
|---|---:|
| Successful inference cycles | 467 |
| Median classification interval | 1,390 ms |
| Windows classified as crying | 84 |
| Windows classified as noise | 383 |
| Highest crying confidence | 99.61% |
| RainMaker crying alerts reported in device logs | 23 |
| Crying-state updates | 47 (23 true, 24 false) |
| Inference errors | 0 |
| Discarded audio windows | 0 |
| Final consecutive noise classifications | 146 |

</div>

Example serial output:

```text
I (355872) audio: Crying: 97.66% | Noise: 2.34%
I (359492) app-mem: ------- mem stats -------
I (359492) app-mem: internal    :      79924 (free) /     286232 (total)
I (359492) app-mem: largest     :      43008 (bytes)
I (359492) app-mem: minimum     :      16340 (bytes)
```

The device completed the recorded run without inference errors or discarded windows. Free heap recovered to approximately 80 KB between inferences.

The serial log does not associate each audio window with a ground-truth label. The classification counts therefore describe model outputs, not correct detections or an accuracy percentage.

### Network and Notification Tests

<div align="center">

| Test | Observed result |
|---|---|
| Network reconnection | Successful |
| RainMaker crying notifications | Received promptly following terminal classification |
| RainMaker crying-state reporting | Successful |

</div>

Notification delay and reconnection time were not measured separately.

### Previous ESP32-S3 Verification

Before the 0.6 confidence threshold was introduced, the ESP32-S3 was tested for approximately one hour. Recorded cries were detected at distances up to 3.6 m, in different rooms and with background noise. No false detections were observed during normal room noise or silence, although sustained higher-pitched speech occasionally triggered crying detection. Crying status turned off after playback stopped.

Room-to-room tests, crying with simultaneous background noise, silence and higher-pitched speech have not been separately documented for the classic ESP32.

### Video Demonstration

[Watch the baby-cry detection demonstration on YouTube](https://youtube.com/shorts/FGJlKKYMMis)

### Evidence Records

| Record | Available evidence | Status |
| --- | --- | --- |
| Wiring | Circuit diagram in [Pin Configuration](#pin-configuration) | Linked image retained from the previous README |
| Functional demo | YouTube recording above | Existing demo link |
| Runtime and heap | Tables and serial excerpt in this README | Original full log is not included in this checkout |
| Unit tests | Earlier 34-case result | Suite and native environment absent from this checkout |
| Static analysis | Earlier Cppcheck and Clang-Tidy results | Not rerun; referenced helper is absent |
| Recovery and endurance | Qualitative reconnection result | Repeated recovery and long-duration testing remain to be recorded |

### Troubleshooting

<details>
<summary><strong>No audio confidence appears in the serial monitor</strong></summary>

Use 115200 baud and complete Wi-Fi provisioning first. Audio starts after `driver.start()` returns. Check for `Audio initialization failed`, I²S errors, discarded windows, or inference errors. Verify microphone power and pin connections.

</details>

<details>
<summary><strong>Audio windows are discarded or classification is unreliable</strong></summary>

Verify SCK → GPIO 4, WS → GPIO 16, SD → GPIO 2, and L/R → GND. The firmware reads the left slot. Failed reads, short reads, and receive-queue overflows discard the current window. Compare confidence across several recordings; recorded white-noise rejection was inconsistent.

</details>

<details>
<summary><strong>The app does not receive a new crying alert</strong></summary>

Confirm the device is provisioned and connected, and inspect the serial classification scores. An alert is raised only when the local state changes from not crying to crying. Repeated crying windows do not raise repeated alerts. Notification delivery requires network connectivity.

</details>

<details>
<summary><strong>The board fails to boot or upload after microphone wiring</strong></summary>

GPIO 2 is a strapping pin. Check its external wiring and identify the serial port with `pio device list`. Close the serial monitor before uploading. Preserve RainMaker factory data during firmware updates.

</details>

## Engineering Decisions

<div align="center">

| Decision | Reason |
|---|---|
| Classic ESP32 deployment | Exposes memory constraints that the previous PSRAM-equipped board masked. |
| Native I²S and no ESP-SR AFE | Removes incompatible dependencies and reduces processing overhead. |
| Regular rather than continuous inference | Prioritizes reliable operation within available RAM over immediate detection. |
| Larger Bluetooth callback task stack | Addresses the observed `BTC_TASK` stack overflow during BLE authentication. |
| Delayed audio startup | Reduces memory contention during initial provisioning. |
| Inline audio logic in `AppAudio.hpp` | Keeps capture and inference in one class; the former shared utility header and native tests are absent from this checkout. |

</div>

## Limitations

- Capture pauses during inference, so short cries may be missed.
- Classification uses non-overlapping windows without smoothing; high-confidence errors can change the crying state.
- The model has not been retrained for the current raw microphone pipeline. White-noise rejection and detection across different cry recordings remain inconsistent.
- Failed captures are discarded. Failed inference leaves the previous state unchanged, and failed initialization prevents detection.
- Audio startup depends on network startup; remote alerts require connectivity. No local alert or store-and-forward mechanism exists.
- Network reconnection was successful during testing, but long-term reliability under repeated reconnection and memory pressure has not been measured.
- OTA updates are unavailable with the factory-only application layout.
- Sound testing used playback recordings, not a real infant. The prototype is not a substitute for direct supervision.

## Future Improvements

- Extended runtime testing and measurement of notification latency, reconnection time and the remaining sound-test conditions.
- Measurement of microphone sample range and RMS, and separate profiling of model and network RAM.
- Model retraining with white noise and other difficult noise samples; higher-pitched speech can be included if false detections persist.
- Evaluation of classification smoothing and local alerts within latency and memory constraints.
- Restore production-linked native unit tests and a native PlatformIO environment, then rerun tests and static analysis against this revision.

## References and Acknowledgments

- README layout adapted from [ESP32 Smart Home by REGINE-BERMUDO](https://github.com/REGINE-BERMUDO/ESP32_Smart_Home), including its centered header, navigation, architecture sections, and evidence organization. The banner is an original SVG for this repository; badge images are served by Shields.io.

- Edge Impulse model: [Baby-cry-detector by Mandy Madongyi](https://studio.edgeimpulse.com/public/92154/latest), cloned and used without retraining.
- [Edge Impulse inferencing SDK (C++)](https://github.com/edgeimpulse/inferencing-sdk-cpp)
- [ESP RainMaker](https://github.com/espressif/esp-rainmaker)
- [ESP-IDF Programming Guide – I²S](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-reference/peripherals/i2s.html)
- [ESP-IDF Programming Guide – Memory Types](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-guides/memory-types.html)
- [ESP-IDF Programming Guide – Heap Memory Allocation](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-reference/system/mem_alloc.html)
- [INMP441 datasheet](https://invensense.tdk.com/wp-content/uploads/2015/02/INMP441.pdf)
- [ESP Component Registry: esp-dsp](https://components.espressif.com/components/espressif/esp-dsp)
- [ESP Component Registry: rmaker_app_network](https://components.espressif.com/components/espressif/rmaker_app_network)
- [ESP Component Registry: qrcode](https://components.espressif.com/components/espressif/qrcode)
- [Developing IoT Projects with ESP32, 2nd edition (Packt, code repository)](https://github.com/PacktPublishing/Developing-IoT-Projects-with-ESP32-2nd-edition)
- [FreeRTOS iot-reference-esp32, Wi-Fi networking](https://github.com/FreeRTOS/iot-reference-esp32/tree/main/main/networking/wifi)

---

<div align="center">

**Baby Cry Detection System** · Local inference · ESP32 · Remote crying alerts

[Back to top](#baby-cry-detection-system)

</div>
