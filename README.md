# ESP32 Smart Baby Monitor

This version was an attempt to run the baby monitor on a classic ESP32 with only **4 MB of SPI flash, limited internal RAM (including IRAM), and no external PSRAM** instead of the original ESP32-S3 N16R8. The attempt was successful: the device performed on-device audio classification and generated crying-status updates and alert reports through ESP RainMaker. Controlled functional verification of the updated firmware is still pending. Moving to the more constrained hardware made the memory requirements of the model, audio buffers, networking, and FreeRTOS tasks much clearer.

## Overview

The device captures one second of audio from an INMP441 microphone using the native ESP-IDF I²S driver. Edge Impulse extracts spectrogram features and classifies the audio as `crying` or `noise`. The model runs locally on the ESP32 and was cloned from an existing Edge Impulse project without retraining.

When the crying state changes, the device updates the read-only **Baby crying** parameter in ESP RainMaker. An alert is raised when crying starts.

This version uses regular inference instead of continuous inference. An immediate result is not necessary for this application, so recording and classification are performed sequentially to reduce memory pressure.

## Features

- Native I²S audio capture from an INMP441 microphone, without a third-party microphone driver.
- On-device Edge Impulse classification using an INT8 model compiled with the EON Compiler.
- One-second recordings at 16 kHz, followed by regular inference.
- Model-defined crying confidence threshold of 60%, with crying also required to have the highest confidence.
- RainMaker read-only crying status and alerts when crying starts.
- Wi-Fi provisioning through Bluetooth LE with MAC-based proof of possession.
- Confidence scores for both classes printed after every successful inference.
- Internal RAM statistics printed every five seconds after network startup.
- Detection and recovery of incomplete audio windows, read failures, and I²S receive-queue overflows.
- Operation on a classic ESP32 without PSRAM or ESP-SR AFE preprocessing.

## Learning Objectives

- Deploy a pretrained audio classification model on a memory-constrained microcontroller.
- Read and convert microphone audio using the ESP-IDF I²S API.
- Understand how model inference, temporary DSP allocations, audio buffers, and networking compete for internal RAM.
- Adapt the inference strategy and task design to suit the available hardware.
- Report local classification results to ESP RainMaker.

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

The firmware uses four application classes:

| Class | Responsibility |
|---|---|
| `AppDriver` | Initializes NVS and the RainMaker network component; starts Wi-Fi provisioning or connection. |
| `AppAudio` | Configures native I²S, captures audio, runs classification, and reports changes in crying state. |
| `AppRmaker` | Creates the RainMaker node and device, updates parameters, and raises alerts. |
| `AppMem` | Reports internal byte-addressable heap statistics. |

`AppAudio` receives a `std::function<void(bool)>` callback in `main.cpp`. When the crying state changes, this callback calls `AppRmaker::update()`. The audio class does not depend directly on RainMaker.

### Startup Sequence

1. Initialize NVS and the network component.
2. Initialize and start ESP RainMaker.
3. Start network provisioning or connect using saved Wi-Fi credentials.
4. Print the first memory report after network startup returns successfully.
5. Initialize audio and start the audio task if initialization succeeds.
6. Print another memory report and start periodic memory monitoring.

The application does not print its own memory statistics while waiting for Wi-Fi provisioning. The RainMaker and ESP-IDF logs remain enabled. Network startup does not explicitly wait for MQTT to connect, so MQTT initialization can still overlap the first audio recording.

### Edge Impulse Model

The model is compiled into the firmware from `tflite-model/`. Its read-only data can reside in flash, while feature extraction and the model's working buffers require RAM. There is no separate model partition or model download at runtime.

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

The generated metadata also defines four slices of 4,000 samples for continuous inference, but the current firmware does not use that mode.

### Model Performance

The original model's training and performance figures are retained for reference. They are not measurements of this firmware.

| Item | Value |
|---|---|
| Original training data | 846 one-second samples (14 min 6 s) |
| Original float32 accuracy | 93.2% validation, 93.0% test |
| INT8 accuracy shown in Edge Impulse Studio | 93.01% |

The most recent Edge Impulse Studio deployment estimates use the **Espressif ESP-EYE (ESP32 at 240 MHz)** target with the EON Compiler and INT8 quantization:

| Metric | Spectrogram | NN classifier | Total |
|---|---:|---:|---:|
| Latency | 208 ms | 71 ms | 279 ms |
| RAM | 27.8 KB | 30.7 KB | 30.7 KB |
| Flash | — | 62.2 KB | — |

These are Studio estimates for the selected impulse, not the total memory or latency of the application. The actual ESP32 boot log reports a CPU frequency of 160 MHz. The first successful full-window inference in the preliminary hardware log took 371 ms.

## Hardware / Software

### Hardware

| Part | Notes |
|---|---|
| Classic ESP32 development board | 4 MB SPI flash, DIO mode at 40 MHz; no PSRAM; tested at 160 MHz |
| INMP441 microphone | Digital I²S microphone, powered at 3.3 V |

The PlatformIO board definition is `esp32dev`.

### Software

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

The dependency versions shown are the constraints from `src/idf_component.yml`. The exact resolved component versions are recorded in `dependencies.lock`, when present.

The ESP-SR AFE, third-party INMP441 drivers, and their supporting components from the previous implementation are no longer required.

## Pin Configuration

The pins are defined directly in `AppAudio.hpp`, not in `sdkconfig.defaults`.

| INMP441 pin | ESP32 connection |
|---|---|
| SCK (BCLK) | GPIO 4 |
| WS (LRCLK) | GPIO 16 |
| SD (DATA) | GPIO 2 |
| L/R | GND (left channel) |
| VDD | 3.3 V |
| GND | GND |

The microphone's L/R pin is wired to GND to select the left channel. The ESP32 provides the I²S bit clock and word-select clock. No audio output or external master-clock signal is configured.

GPIO 2 is a strapping pin on the classic ESP32. If the board has trouble booting or flashing, check its external wiring.

<div align="center">

<img width="487" height="810" alt="Circuit Diagram" src="https://github.com/user-attachments/assets/7665e614-f60e-4428-abf9-f31ae09f1a03" />

*Previous ESP32-S3 circuit diagram, retained for replacement. Use the pin table above for the current wiring.*

</div>

### Audio Settings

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

The native driver reads stereo frames so that the microphone's left slot can be extracted reliably. The right slot is discarded. The firmware converts 32-bit microphone words to 16-bit PCM by shifting right by 16 bits. The PCM values are converted to floats only when Edge Impulse requests samples through its signal callback.

The code discards 17 read blocks during initial microphone startup and two blocks when restarting after a successful capture cycle. This gives the microphone time to produce valid samples after its clocks resume.

## Task Design

| Application task | Core | Priority | Stack (bytes) | Job |
|---|---:|---:|---:|---|
| `audio` | 1 | 4 | 12,288 | Captures one window, pauses I²S, runs Edge Impulse inference, logs confidence and reports crying-state changes. |
| Memory timer callback | ESP timer task | — | Shared timer-task stack | Reports heap statistics every five seconds. |

ESP-IDF also creates its own networking, Bluetooth, timer, and system tasks. They are not counted as application-created audio tasks.

There is no separate audio capture task, audio queue, AFE task, or mutex-protected shared audio window. The native I²S driver still manages its internal DMA buffers and receive queue. Its overflow callback increments a counter protected by a critical section. If a read fails, returns incomplete data, or the counter changes, the current recording is discarded and retried.

### Classification Logic

A crying result is accepted only when:

```cpp
audio_utils::is_crying(
    result.classification[0].value,
    result.classification[1].value,
    float(EI_CLASSIFIER_THRESHOLD));
```

Index 0 is crying and index 1 is noise. The helper returns true only when the crying confidence is at least 0.6 and strictly greater than the noise confidence. Equal scores are rejected. A state change is sent to RainMaker, and an alert is raised only when entering the crying state. Confidence scores are always printed after a successful inference, even when the state does not change.

The I²S channel is paused during inference. The next recording begins after classification and notification handling, rather than overlapping the previous recording.

## Repository Structure

```text
ESP32_Smart-Baby-Monitor/
├── README.md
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
    │   ├── AppAudioUtils.hpp # Shared, hardware-independent audio logic
    │   ├── AppDriver.hpp   # NVS and Wi-Fi provisioning
    │   ├── AppMem.hpp      # Internal heap monitoring
    │   └── AppRmaker.hpp   # RainMaker node, parameter, alerts
    ├── src/
    │   ├── main.cpp
    │   ├── CMakeLists.txt
    │   └── idf_component.yml
    ├── test/
    │   └── test_audio/
    │       └── test_main.cpp # Native Unity unit tests
    ├── managed_components/ # Generated during dependency resolution
    ├── sdkconfig.esp32dev  # Generated environment-specific configuration
    └── .pio/               # Generated build output
```

The three Edge Impulse directories must remain at the repository root. The build checks their existence before compiling the firmware.

## Getting Started

1. Clone the repository and open the firmware folder:

   ```bash
   git clone https://github.com/Kinit-Gwapo/ESP32_Smart-Baby-Monitor.git
   cd ESP32_Smart-Baby-Monitor/ESP32_Firmware
   ```

2. Install PlatformIO, open the `ESP32_Firmware` folder, and connect the microphone according to the pin table.
3. Build and upload the firmware.
4. Pair an unprovisioned device using the ESP RainMaker app and Bluetooth LE. If QR display is enabled in the network component, scan the QR code from the serial monitor. Pairing uses MAC-based proof of possession (`POP_TYPE_MAC`).
5. Open the serial monitor to check audio confidence, inference errors, and memory usage. View crying status and alerts in RainMaker.

The RainMaker factory partition must contain or obtain the credentials required by the chosen RainMaker claiming/provisioning workflow. Preserve the factory data if it has already been provisioned; reflashing the application is different from erasing the entire flash chip.

## Building the Project

Run from `ESP32_Firmware/`:

```bash
pio run -e esp32dev
pio run -e esp32dev -t upload
pio device monitor --baud 115200
```

The build uses the `esp32dev` environment, ESP-IDF, and `partition.csv`. PlatformIO embeds the RainMaker MQTT, claim-service, and OTA server certificates from the managed RainMaker component. The presence of an OTA certificate does not enable OTA firmware updates with the current partition layout.

### SDK Configuration

| Setting | Value |
|---|---|
| SPI flash | 4 MB, DIO, 40 MHz |
| PSRAM | Disabled |
| Partition table | Custom (`partition.csv`) |
| Provisioning | BLE, provisioning-only mode |
| Bluetooth host | Bluedroid |
| BTC task stack | 8,192 bytes |
| RainMaker factory partition | `fctry` |

These settings are stored in `sdkconfig.defaults`. Environment-specific `sdkconfig.esp32dev` is generated during configuration and can be excluded from Git as long as the required settings are retained in the defaults. Track the dependency lockfile if available to preserve the resolved component versions.

### Partition Table

| Name | Type | Subtype | Offset | Size |
|---|---|---|---|---|
| `nvs` | data | nvs | `0x9000` | 24 KiB |
| `phy_init` | data | phy | `0xf000` | 4 KiB |
| `factory` | app | factory | `0x10000` | 4,008 KiB (`0x3ea000`) |
| `fctry` | data | nvs | `0x3fa000` | 24 KiB |

The `factory` partition contains the firmware and embedded Edge Impulse model. The `fctry` partition stores RainMaker factory data. The layout fills the 4 MiB flash chip, including bootloader, partition-table and reserved areas. There is no separate ESP-SR model partition and no OTA app slot.

### Build Rules

- The firmware sources and the local Edge Impulse SDK and trained model are compiled with CMake.
- CMSIS files, selected TensorFlow Lite files, ESP-NN test files, chip-specific ESP-NN kernels for other ESP32 variants, and the bundled esp-dsp port are excluded.
- The external `espressif/esp-dsp` component provides DSP support. ESP-NN is enabled through `EI_CLASSIFIER_TFLITE_ENABLE_ESP_NN=1`.
- The application component is built with `-O3`, with selected warning settings and `-fno-if-conversion`.
- `gather.cc` is compiled with `-O0` as a workaround for an earlier Xtensa GCC internal compiler error.
- The current component CMake file explicitly requires `espressif__esp-dsp` and `espressif__rmaker_app_network`; the firmware uses the native ESP-IDF I²S driver, not an external microphone component.

If switching from the earlier ESP32-S3 environment, back up any custom generated SDK configuration, use the classic ESP32 defaults, and clean the old build cache before rebuilding. Do not manually modify managed components.

## Memory Requirements

The main purpose of this hardware change was to understand the application's RAM requirements instead of depending on PSRAM.

### Earlier ESP32-S3 vs. Classic ESP32

| Memory | Earlier ESP32-S3 (approx.) | Classic ESP32 (measured) |
|---|---:|---:|
| SPI flash capacity | 16 MB | 4 MB |
| External PSRAM capacity | 8 MB | None |
| PSRAM used | About 300 KB | 0 |
| Internal RAM used between inferences | About 200 KB | 206,248 bytes (201.4 KiB) |
| Internal RAM free between inferences | About 100 KB | 79,968 bytes (78.1 KiB) |

The earlier values came from observations during ESP32-S3 testing, not a saved log. The classic ESP32 values come from a preliminary serial log recorded before the unit-test refactor. This is a comparison of the earlier and current **application implementations**, not an isolated measurement of the trained model. The combined RAM usage decreased substantially, but the removal of the AFE and changes to audio buffering and inference all contributed to that difference.

### Internal Heap on the Classic ESP32

`AppMem` measures internal, byte-addressable heap memory using `MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT`. These values do not represent the entire on-chip SRAM or the size of the instruction RAM alone.

| Metric | Observed result |
|---|---:|
| Total monitored internal heap | 286,216 bytes (279.5 KiB) |
| Free before audio initialization | 183,980 bytes |
| Free immediately after audio initialization/start | 128,120 bytes |
| Typical free between inferences (later in test) | 79,968 bytes (78.1 KiB) |
| Typical used between inferences | 206,248 bytes (201.4 KiB) |
| Lowest periodically sampled free memory | 24,524 bytes (23.9 KiB) |
| Largest free block between inferences | 43,008 bytes (42 KiB) |
| Minimum free heap reported since boot | 15,996 bytes (15.6 KiB) |

The boot log also listed an approximately 11 KiB IRAM heap region. This is separate from the byte-addressable internal heap figures above. The observed reduction in free heap during startup or inference includes other system activity and cannot be treated as an isolated model allocation measurement.

### Audio Memory

| Allocation | Size |
|---|---:|
| Single PCM window (8 × 4,000 bytes) | 32,000 bytes |
| I²S read buffer | 2,048 bytes |
| DMA payload (4 × 2,048 bytes) | 8,192 bytes |
| Audio task stack | 12,288 bytes |
| Subtotal | 54,528 bytes |

The subtotal excludes allocation overhead, DMA descriptors, I²S driver structures, Edge Impulse working memory, networking and other system components.

The PCM window is split into smaller allocations because free heap is not necessarily one contiguous block. This reduces the size of each required allocation without reducing the total sample count.

### What Changed During the Port

Continuous inference originally ran into DSP allocation failures and could not allocate the tensor arena or an additional feature matrix. There was free RAM, but the largest contiguous free block was too small for some allocations. Continuous inference also competed with RainMaker and the TLS connection during startup.

Regular inference removes the persistent continuous-feature buffer and uses a single sequential recording/classification task. Temporary allocations are released after inference, allowing free heap to return to approximately its earlier level. The preliminary hardware log shows a 42 KiB contiguous block between inferences, compared with a previously observed 25,600-byte block during the continuous-inference attempt.

Flash is useful for storing the firmware, embedded model weights and other read-only data. It cannot directly substitute for writable RAM needed by the tensor arena, DSP matrices, DMA buffers or task stacks.

## Unit Testing

Unit testing uses Unity 2.6.1 through PlatformIO. The firmware and native test suite now share the same hardware-independent functions in `AppAudioUtils.hpp`. This allows the application logic to be tested directly on the development computer without connecting an ESP32.

The previous circular-buffer tests were replaced with tests for the current segmented PCM window. The classification and state-change tests were updated to match the current firmware.

### Test Coverage

| Function | Purpose | Test cases |
|---|---|---:|
| `convert_sample()` | Convert 32-bit microphone samples to signed 16-bit PCM, including boundary values | 6 |
| `append_frames()` | Extract left-channel samples, fill segmented PCM storage, and stop at the end of a complete one-second window without overwriting | 5 |
| `read_samples()` | Preserve sample order across chunks; check offset, length, and boundary conditions | 6 |
| `valid_audio_read()` | Reject failed reads, incomplete reads, and receive-queue overflows | 4 |
| `is_crying()` | Verify the 0.6 threshold, compare crying and noise scores, and reject equal scores | 8 |
| `update_crying_state()` | Update the state before invoking callbacks; notify only on a change; support an empty callback | 5 |
| **Total** | | **34** |

### Native Testing

The tests are located in `test/test_audio/test_main.cpp`. The native environment in `platformio.ini` is configured as follows:

```ini
[env:native]
platform = native
test_framework = unity
test_speed = 115200
test_build_src = no
test_filter = test_audio
build_flags = -std=c++17
```

Run from the firmware folder:

```bash
pio test -e native
```

### Test Results

The native test run completed successfully.

| Category | Passed | Failed |
|---|---:|---:|
| Audio sample conversion | 6 | 0 |
| Segmented audio window | 11 | 0 |
| I²S read validation | 4 | 0 |
| Classification | 8 | 0 |
| Crying state and callbacks | 5 | 0 |
| **Total** | **34** | **0** |

```text
Environment    Test        Status    Duration
-------------  ----------  --------  ------------
native         test_audio  PASSED    00:00:14.319

34 test cases: 34 succeeded in 00:00:14.319
```

All 34 tests passed, a 100% pass rate for the defined unit tests. This is not a measurement of model accuracy.

### Test Scope

Native testing covers the same utility functions used in the firmware, without requiring ESP-IDF or the external components. Embedded testing is optional for these functions. Actual microphone operation, I²S timing and overflow handling on hardware, FreeRTOS task execution, model inference, memory usage and RainMaker communication must still be checked using the physical ESP32.

## Static Code Analysis

Cppcheck and Clang-Tidy were run through PlatformIO against the updated classic ESP32 firmware. Selected external SDK, model-parameter and managed-component paths are excluded from the checks so that analysis focuses on the application code.

```bash
pio check -e esp32dev
```

### Results

| Tool | Status | High | Medium | Low | Duration |
|---|---|---:|---:|---:|---:|
| Cppcheck | PASSED | 0 | 0 | 0 | 38.514 s |
| Clang-Tidy | PASSED | 0 | 2 | 0 | 6.746 s |
| **Total** | **PASSED** | **0** | **2** | **0** | **45.260 s** |

Cppcheck reported no defects. Clang-Tidy reported two medium-severity warnings in `AppAudioUtils.hpp`:

```text
include/AppAudioUtils.hpp:17: [medium:warning] 3 adjacent parameters of 'valid_audio_read' of convertible types are easily swapped by mistake [bugprone-easily-swappable-parameters]

include/AppAudioUtils.hpp:50: [medium:warning] 2 adjacent parameters of 'read_samples' of similar type ('size_t') are easily swapped by mistake [bugprone-easily-swappable-parameters]
```

The warnings concern the possibility of accidentally swapping arguments that have similar or convertible types. They do not identify an actual incorrect call. The current parameter order has been retained to keep the functions simple, and the relevant behavior is covered by unit tests.

The checks use the configuration in `platformio.ini`. Both tools passed; the two remaining warnings are documented rather than hidden.

## Functional Verification

**Status: Pending for the updated classic ESP32 firmware.** The native unit tests and static analysis are complete, but controlled hardware tests have not yet been repeated after the latest changes.

### Preliminary Classic ESP32 Hardware Run

A preliminary serial log recorded before the unit-test refactor confirms that the firmware boots, connects to RainMaker, captures audio windows, runs Edge Impulse classification, updates the crying parameter and reports alerts without external PSRAM.

| Test or metric | Observed result |
|---|---|
| Boot on a classic ESP32 with 4 MB flash | Successful |
| Wi-Fi and MQTT connection | Successful |
| Successful classification cycles | 181 |
| Observation period between first and last classification | About 4 minutes 12 seconds |
| First successful inference time | 371 ms |
| Median classification interval | 1,400 ms |
| Confidence logging | Both crying and noise scores were printed |
| Highest crying confidence | 93.36% |
| Results meeting the 60% crying threshold | 6 |
| RainMaker crying alerts reported in device logs | 6 |
| Inference errors | None observed |
| Discarded audio windows | 2 during startup; classification recovered |
| Memory behavior | Free heap returned to about 80 KB between inference cycles |

The logs contain state updates and alerts when the threshold was met, followed by updates clearing the crying state. They confirm the classification and reporting code paths, but do not independently verify delivery to a phone or establish detection accuracy.

Example output from the saved log:

```text
I (10712) audio: Inference 371 ms; free=79884 largest=43008
I (10712) audio: Crying: 52.73% | Noise: 47.27%
...
I (237052) app-mem: ------- mem stats -------
I (237052) app-mem: internal    :      79968 (free) /     286216 (total)
I (237052) app-mem: largest     :      43008 (bytes)
I (237052) app-mem: minimum     :      15996 (bytes)
```

The varying confidence scores and successful inference logs show classification is operating. A controlled microphone test using silence and known sounds is still needed to independently measure input quality. This preliminary log does not provide ground-truth labels for each recording, so its six threshold-crossing results cannot be used to calculate accuracy or a false-positive rate.

### Historical ESP32-S3 Sound Tests

The previous ESP32-S3 implementation was tested for about one hour using recorded baby cries played from YouTube, at distances up to 3.6 m, in different rooms and with background noise.

| Historical test | Observed result |
|---|---|
| Recorded cry near the microphone | Detected |
| Recorded cry at distances up to 3.6 m | Detected |
| Recorded cry with background and crowd noise | Detected |
| Recorded cry in different rooms | Detected |
| Normal room noise | No false detections observed |
| Silence | No false detections observed |
| Cry stops | Crying status turned off |
| Sustained higher-pitched speech | Occasional false detections |

These results were obtained before the confidence threshold was implemented and under the earlier ESP32-S3 audio-processing design. The same controlled tests have not yet been documented for the current classic ESP32 firmware.

### Planned Functional Tests

| Test | Expected result | Status |
|---|---|---|
| Recorded baby cry near the microphone | Crying status turns on and an alert is raised | Pending |
| Recorded baby cry at distances up to 3.6 m | Crying is detected where audio is sufficiently clear | Pending |
| Recorded cry with background or crowd noise | Crying is detected | Pending |
| Recorded cry in different rooms | Crying is detected where audio is sufficiently clear | Pending |
| Normal room noise and silence | Crying status remains off | Pending |
| Crying stops | Crying status turns off after classification | Pending |
| Higher-pitched speech | Crying status remains off | Pending |
| Extended operation and network reconnection | Inference resumes or continues without persistent memory failures | Pending |
| RainMaker status and alert delivery | Status and alerts are received in the app | Pending |

Results will be recorded after testing, including detection distance, false detections, memory behavior and inference latency.

## Engineering Decisions

| Decision | Reason |
|---|---|
| Move from ESP32-S3 to classic ESP32 | Demonstrate deployment on more constrained hardware, expose actual RAM requirements, and eliminate dependence on PSRAM. |
| Use native ESP-IDF I²S | Remove incompatible microphone component dependencies and keep microphone configuration in the application. |
| Remove ESP-SR AFE | Reduce dependencies and working memory; the original trained model can accept raw PCM through the Edge Impulse SDK. |
| Use regular inference | Continuous inference required additional feature storage and failed under the available memory constraints. A roughly 1.4-second cycle is acceptable for the intended experiment. |
| Use one audio worker | Sequential capture and classification avoid sharing an audio window between tasks and eliminate the additional audio task and queues. |
| Segment the PCM window | Avoid requiring a single contiguous 32,000-byte allocation in a fragmented heap. |
| Pause I²S during inference | Avoid continuously filling receive buffers when the worker is processing the previous recording. |
| Use the model's threshold | Keep the original 60% confidence requirement and require crying to score higher than noise. |
| Report only state changes | Avoid unnecessary RainMaker updates and repeated alerts for an unchanged crying state; serial confidence logging remains independent. |
| Increase Bluetooth callback task stack | Address an observed `BTC_TASK` stack overflow during RainMaker BLE authentication. |
| Start audio and memory logs after Wi-Fi startup | Avoid running the audio application during initial Wi-Fi provisioning. |
| Share utility functions with native unit tests | Test the production audio-processing logic without duplicating its implementation. |
| Compile the model into firmware | Keep inference local and avoid downloading the model at runtime. |
| Monitor the largest free block and minimum free heap | Total available RAM alone did not explain the allocation failures; contiguous memory and peak usage also matter. |

## Limitations

- Audio is not captured while inference runs. Short cries occurring entirely during this gap can be missed.
- The device classifies independent one-second recordings, not overlapping windows. There is no classification smoothing.
- The model has not been retrained or tuned for the new microphone-processing pipeline without AFE. High-confidence incorrect classifications can still trigger alerts.
- Model accuracy figures come from the original project or Edge Impulse Studio, not controlled testing of the current device.
- A failed capture is discarded; a failed inference leaves the last reported crying state unchanged.
- If audio initialization fails, the audio task does not start; the RainMaker application can continue, but it cannot detect crying.
- The application requires successful network startup before beginning audio monitoring. Once running, inference itself is local, but remote RainMaker reporting requires connectivity. There is no local alert or store-and-forward mechanism.
- Wi-Fi reconnection and MQTT/TLS reconnects can temporarily increase RAM usage. Long-term operation and reconnection under memory pressure have not yet been verified.
- The current partition table has only one factory application partition, so OTA firmware updates are not supported.
- Sound testing used recordings in the previous implementation; the system has not been validated with a real infant and should not be relied on as the only method of supervising a child.

## Future Improvements

- Repeat the controlled crying, silence, background noise, high-pitched speech and distance tests on the classic ESP32 using the current 60% threshold.
- Monitor heap and inference timing over a longer run, including Wi-Fi disconnects and reconnects.
- Measure microphone sample range and RMS to independently verify I²S input quality.
- Investigate model-only and network-only RAM measurements to distinguish their memory requirements.
- Maintain the native tests and repeat static analysis when the audio architecture changes.
- Retrain or optimize the model for high-pitched speech false positives if the updated tests show that they still occur.
- Consider classification smoothing or a local alert if required, while maintaining reasonable detection latency.

## References and Acknowledgements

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
