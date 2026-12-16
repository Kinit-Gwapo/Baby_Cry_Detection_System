# ESP32 Smart Baby Monitor

Detects baby crying on an ESP32-S3 using a microphone and sends the result to ESP RainMaker.

## Overview
The device reads audio from an INMP441 microphone, cleans it with the ESP-SR audio front-end (AFE), and classifies it with an Edge Impulse model. The model is compiled into the firmware, so classification runs on the device. It has two labels: `crying` (index 0) and `noise` (index 1). When the result changes, the device updates a RainMaker parameter. It also raises an alert when crying starts.

The model is a clone of an existing Edge Impulse project. It was not retrained for this project.

## Features
- I²S audio capture from an INMP441 microphone
- ESP-SR AFE preprocessing (type: VC, mode: low cost)
- On-device classification with an Edge Impulse model built into the firmware (label 0 = crying), using the model-defined confidence threshold of 0.6.
- Classification once per second on a 16000-sample window
- RainMaker read-only "Baby crying" toggle and a "crying" alert
- Pairing with a QR code and Bluetooth LE, with MAC-based proof of possession
- Error logs for allocation, AFE, microphone, and model checks
- Audio tasks start only if audio initialization succeeds
- Heap usage log every 5 seconds

## Learning Objectives
The main focus of this project is machine learning.
- Deploy a pretrained audio model on an ESP32-S3.
- Prepare microphone audio for the model (ESP-SR AFE and a rolling 1-second window).

## System Architecture
```mermaid
flowchart TD
    mic["INMP441 microphone"] -->|I²S| driver["Driver task"]
    driver --> queue["Queue: 512-sample blocks"]
    queue --> feed["feedTask"]
    feed --> afe["ESP-SR AFE"]
    afe --> detect["detectTask"]
    detect --> buffer["Shared feature buffer (mutex protected)"]
    buffer --> action["actionTask: once per second"]
    action --> model["Edge Impulse classification"]
    model -->|Crying state changes| callback["AppAudio callback"]
    callback --> rmaker["AppRmaker::update() → ESP RainMaker"]
```

The `inmp441` driver reads the microphone in its own task and passes blocks of 512 samples to `feedTask` through a queue.

`AppAudio` reports results through a callback, `std::function<void(bool)>`, set in `main.cpp`. The callback calls `AppRmaker::update()`.

Startup order in `app_main`: memory print, driver init, RainMaker init, audio init, memory print, RainMaker start, driver start, audio start (only if audio init succeeded), memory monitor.

**Where the models are**
- Edge Impulse model: compiled into the firmware from `tflite-model/`. It is stored in the `factory` app partition and runs on the device. It comes from the 'Baby-cry-detector' project by Mandy Madongyi.
- ESP-SR: no wake-word, command, or noise-suppression model is selected in `sdkconfig`. Noise suppression and voice detection use the WebRTC options.

<div align="center">

**Edge Impulse model (from `model_metadata.h` and `model_variables.h`)**
| Item | Value |
|---|---|
| Labels | `crying` (0), `noise` (1) |
| Input | 16000 samples at 16 kHz (1 second), one channel |
| Preprocessing | Spectrogram: frame length 0.02 s, stride 0.01 s, FFT length 128, noise floor -52 dB |
| Model input size | 6435 features |
| Classifier | Keras classification, quantized to int8, compiled with the EON Compiler |
| Tensor arena size | 36851 |
| Edge Impulse Studio version | 1.98.2 |
| Confidence threshold | 0.6 (`EI_CLASSIFIER_THRESHOLD`) |
| Performance calibration | Disabled |
| Slices per model window | 4 |
| Samples per slice | 4000 |
| Inference method | Full-window classification (`run_classifier()`) |

**Model results (from the original project)**
| Item | Value |
|---|---|
| Training data | 846 samples, 14 min 6 s, audio at 16 kHz, 1 s per sample |
| Labels | `crying`, `noise` |
| Accuracy (float32, before optimization) | 93.2% validation, 93.0% test |
| Estimated on-device performance (Cortex-M4F 80 MHz, int8) | 137 ms latency, 30.7 KB peak RAM, 62.2 KB flash |

</div>

These numbers come from the original project page, not from this device. The deployed model is quantized to int8, so its accuracy may differ from the float32 figures. The speed and memory figures are estimates for a Cortex-M4F, not for the ESP32-S3.

## Hardware / Software

<div align="center">
  
**Hardware**
| Part | Notes |
|---|---|
| ESP32-S3 N16R8 | 16 MB flash (Quad SPI, QIO, 40 MHz), 8 MB PSRAM (Octal, 40 MHz) |
| INMP441 microphone | I²S input |

PlatformIO board definition: `esp32-s3-devkitc-1`.

**Software**
| Item | Version |
|---|---|
| Build tool | PlatformIO, platform `espressif32@^8.0.0`, framework `espidf` |
| Target | ESP32-S3 |
| ESP-IDF | 6.1.0 |
| esp-sr | 2.6.2 |
| esp_rainmaker | 2.3.0 |
| rmaker_app_network | 1.5.1 |
| esp_codec_dev | 1.6.2 |
| esp-dsp | 1.8.2 |
| qrcode | 0.2.0 |
| thewesdev/inmp441 | 0.0.3 |
| hardware_driver (esp-skainet) | commit `97885d4` |
| sr_ringbuf (esp-skainet) | commit `97885d4` |
| Edge Impulse (Studio export) | 1.98.2. The SDK is a local copy in `edge-impulse-sdk/`. |

</div>

## Pin Configuration
Pins are set in `sdkconfig.defaults`.

<div align="center">

| INMP441 Pin | Connected to | Kconfig option |
|---|---|---|
| SCK | GPIO 4 | `INMP441_SCK_PIN` = 4 |
| WS | GPIO 5 | `INMP441_WS_PIN` = 5 |
| SD | GPIO 6 | `INMP441_SD_PIN` = 6 |
| L/R | GND | `INMP441_LR_PIN` = 46 (not used by the driver) |
| VDD | 3.3 V | |
| GND | GND | |

</div>

L/R is wired to GND, which selects the left channel on the INMP441. The driver reads the left slot. The `INMP441_LR_PIN` option is left at its default value and has no effect.

<div align="center">
<img width="487" height="810" alt="Circuit Diagram" src="https://github.com/user-attachments/assets/7665e614-f60e-4428-abf9-f31ae09f1a03" />

**Audio settings**
| Option | Value |
|---|---|
| `INMP441_SAMPLE_RATE` | 16000 |
| `INMP441_BLOCK_SIZE` | 512 |
| `INMP441_QUEUE_LENGTH` | 4 |
| `INMP441_I2S_CHANNEL` | 0 |

</div>

## Task Design
| Task | Core | Priority | Stack (bytes) | Period | Job |
|---|---|---|---|---|---|
| `INMP441 Sensor` (driver) | Not pinned | 1 | 2048 | Continuous | Reads one block from I²S and sends it to the driver queue |
| `feedTask` | 0 | 5 | 8192 | Continuous (waits for a block) | Takes a block from the driver queue, converts 32-bit samples to 16-bit, feeds the AFE |
| `detectTask` | 1 | 5 | 4096 | Per AFE fetch | Fetches cleaned audio, skips invalid results, writes it to the ring buffer, copies it to the feature buffer once the buffer is full |
| `actionTask` | 1 | 5 | 4096 | 1000 ms | Copies the features, runs the classifier, checks whether `crying` is the highest-scoring class and meets the 0.6 confidence threshold, then calls the callback when the crying state changes. Exits if the model sample count is not 16000 or the model has fewer than 2 labels. |

## Inter-Task Communication
- `INMP441 Sensor` task to `feedTask`: a queue inside the `inmp441` driver. Each item is one block (512 samples, 2048 bytes). The queue holds 4 blocks (`INMP441_QUEUE_LENGTH`), about 128 ms of audio. `feedTask` waits until a block is available. The sensor task waits if the queue is full.
- `feedTask` to `detectTask`: through the AFE (`feed()` and `fetch()`).
- `detectTask` to `actionTask`: a shared feature buffer protected by `std::mutex`.
- `actionTask` to RainMaker: the callback passed to `AppAudio::init()`.

The app code itself has no queues or semaphores. The only queue belongs to the driver component.

## Repository Structure
```
ESP32_Smart-Baby-Monitor/
├── edge-impulse-sdk/        # Edge Impulse SDK (from the C++ library export)
├── tflite-model/            # model sources, compiled into the firmware
├── model-parameters/        # model settings
└── ESP32_Firmware/          # PlatformIO project
    ├── platformio.ini
    ├── CMakeLists.txt
    ├── sdkconfig.defaults
    ├── sdkconfig.esp32-s3
    ├── partition.csv
    ├── dependencies.lock
    ├── include/
    │   ├── AppAudio.hpp        # audio capture, AFE, classification
    │   ├── AppDriver.hpp       # NVS and network start
    │   ├── AppMem.hpp          # heap logging
    │   └── AppRmaker.hpp       # RainMaker node, device, parameter
    ├── src/
    │   ├── main.cpp         # startup
    │   ├── CMakeLists.txt   # build rules
    │   └── idf_component.yml  # component dependencies
    ├── lib/
    ├── test/
    ├── managed_components/  # downloaded by the build (includes inmp441)
    ├── .pio/                # PlatformIO build output
    ├── .vscode/
    └── .gitignore
```

The separate testing branch contains `include/AppAudioUtils.hpp` and `test/test_audio/test_main.cpp`, which are used for native unit testing.

`inmp441.hpp` is not part of this repository. It comes from the `thewesdev/inmp441` component, which `idf_component.yml` adds to `managed_components/` during the build.

## Getting Started
1. Clone the repository and open the firmware folder:
   ```bash
   git clone https://github.com/Kinit-Gwapo/ESP32_Smart-Baby-Monitor.git
   cd ESP32_Smart-Baby-Monitor/ESP32_Firmware
   ```
2. Install PlatformIO and open the `ESP32_Firmware` folder in it.
3. Build and flash the firmware (see Building the Project).
4. Pair the device. While the device is not provisioned, it shows a QR code in the serial monitor. Scan it in the ESP RainMaker app, then provision over Bluetooth.

Notes:
- Keep `edge-impulse-sdk`, `tflite-model`, and `model-parameters` at the repository root. If one is missing, the build stops with "Folder not found".
- Pairing uses `POP_TYPE_MAC`. Bluetooth LE (Bluedroid, BLE 4.2) is enabled in `sdkconfig.defaults`.
- The code passes `nullptr` as the models list to `afe_config_init`. `sdkconfig.defaults` still has `CONFIG_MODEL_IN_FLASH=y`, and `partition.csv` still has a 2 MB `model` partition.

## Building the Project
Run from the `ESP32_Firmware` folder:
```bash
pio run                 # build
pio run -t upload       # flash
pio device monitor      # serial monitor, 115200 baud
```

PlatformIO settings (`platformio.ini`): env `esp32-s3`, board `esp32-s3-devkitc-1`, partition table `partition.csv`, monitor speed 115200.

Settings are in `sdkconfig.defaults`:

<div align="center">

| Setting | Value |
|---|---|
| Flash size / mode | 16 MB / QIO, 40 MHz |
| PSRAM | Enabled, Octal, 40 MHz, used by `malloc` |
| Partition table | Custom (`partition.csv`) |
| ESP-SR models | `CONFIG_MODEL_IN_FLASH=y` (no model selected) |
| RainMaker timezone | `Asia/Shanghai` |
| FreeRTOS tick rate | 100 Hz |

</div>

**Partition table (`partition.csv`)**

<div align="center">

| Name | Type | Subtype | Size |
|---|---|---|---|
| `nvs` | data | nvs | 24 KB |
| `phy_init` | data | phy | 4 KB |
| `factory` | app | factory | 4 MB |
| `model` | data | 1 | 2 MB |
| `fctry` | data | nvs | 24 KB (0x6000) |

</div>

- `fctry`: RainMaker factory data (node ID, certificate, private key). Label set by `CONFIG_ESP_RMAKER_FACTORY_PARTITION_NAME`, namespace `rmaker_creds`.

**Build rules (`CMakeLists.txt`)**
- App sources: all files in `src/`.
- Edge Impulse SDK: all C, C++, and assembly files in `edge-impulse-sdk/`, except CMSIS, the ESP-NN tests, a few TensorFlow Lite files, and the bundled esp-dsp port.
- Model: all `.cpp` files in `tflite-model/`.
- ESP-NN acceleration is on (`EI_CLASSIFIER_TFLITE_ENABLE_ESP_NN=1`).
- Compiled with `-O3`. Many compiler warnings are turned off for this component.
- Required components: `esp_hal_lcd`, `hardware_driver`, `sr_ringbuf`, `esp-sr`, `esp_codec_dev`, `esp-dsp`, `rmaker_app_network`.

## Unit Testing

Unit testing is implemented using the Unity testing framework through PlatformIO. The tests focus on the core audio-processing logic that can be tested independently from the ESP32-S3 hardware and ESP-IDF components.

The audio-processing logic was extracted into `AppAudioUtils.hpp` in a separate testing branch to allow hardware-independent unit testing. The main branch retains the original firmware structure, including equivalent classification and confidence-threshold logic.

The unit tests are located in:

```text
test/
└── test_audio/
    └── test_main.cpp
```

### Test Coverage

The `test_audio` test suite contains 22 test cases covering the following functions:

| Function | Purpose | Test Cases |
|---|---|---:|
| `convert_sample()` | Converts 32-bit microphone samples to 16-bit samples | 5 |
| `buffer_ready()` | Determines whether the audio buffer contains enough samples | 2 |
| `append_sample()` | Adds samples to the circular audio buffer and handles overwriting | 1 |
| `copy_ordered_samples()` | Copies circular-buffer samples in chronological order | 1 |
| `select_classification()` | Selects the classification result with the highest confidence value | 3 |
| `is_crying()` | Determines whether crying is the highest-scoring class and meets the confidence threshold | 5 |
| `update_crying_state()` | Updates the crying state and invokes the callback only when the state changes | 5 |
| Total | | 22 |

The tests include normal values, boundary values, circular-buffer overwriting and ordering, crying and noise classification, equal classification scores, confidence values above, at, and below the classifier threshold, crying-state transitions, repeated states, and an empty callback.

### Native Testing

The unit tests are currently executed using PlatformIO's native environment. This allows the hardware-independent processing logic to be compiled and tested directly on the development computer without requiring an ESP32-S3.

The native testing environment is configured in `platformio.ini` as follows:

```ini
[env:native]
platform = native
test_framework = unity
test_build_src = no
build_flags = -std=c++17
```

The tests are executed using:

```bash
pio test -e native
```

### Test Results

The native unit test execution completed successfully:

```text
Environment: native
Test suite:  test_audio
Status:      PASSED
Test cases:  22
Succeeded:   22
Failed:      0
Duration:    12.136 seconds
```

All 22 of 22 unit tests passed.

### Test Scope

Native unit testing is considered sufficient for the scope of this project because the core application logic is hardware-independent and can be tested directly on the development computer.

Embedded unit testing on the actual ESP32-S3 is optional and may be performed for additional verification. Hardware-dependent components, such as the INMP441 microphone, ESP-SR AFE, FreeRTOS task execution, Edge Impulse model inference, and ESP RainMaker communication, are evaluated separately through functional verification.

This approach avoids unnecessary duplication of tests while keeping the testing process simple and maintainable.

Since unit testing is maintained in a separate branch, changes to the production audio-processing logic must also be reflected in the testing branch to keep the test results relevant to the production firmware.

## Static Code Analysis

Static code analysis was performed using Cppcheck and Clang-Tidy through PlatformIO to identify potential programming errors and code-quality issues in the firmware without executing the program. External libraries and generated components were excluded so that the analysis focused on the project's own source code.

The analysis was executed using:

```bash
pio check
```

### Cppcheck

The initial Cppcheck analysis reported the following issues:

```text
include\AppAudio.hpp:45: [medium:warning] Member variable 'AppAudio::m_crying' is not initialized. [uninitMemberVarPrivate]

include\AppRmaker.hpp:22: [low:style] The class 'AppRmaker' does not declare a constructor although it has private member variables which likely require initialization. [noConstructor]

include\AppRmaker.hpp:36: [low:style] C-style pointer casting [cstyleCast]
```

The reported issues were corrected as follows:

- Uninitialized `AppAudio::m_crying` — The member variable was explicitly initialized to prevent it from having an undefined initial value.
- Uninitialized private members in `AppRmaker` — The private pointer variables were initialized directly to `nullptr`. A constructor was not needed because the variables could be initialized in their declarations.
- C-style pointer casting — A function argument used `(void*)this` to explicitly cast the object pointer to `void*`. Since `this` can be passed directly to a parameter that accepts `void*`, the unnecessary C-style cast was removed and `(void*)this` was replaced with `this`.

### Clang-Tidy

The firmware was also analyzed using Clang-Tidy. An initial relevant finding was:

```text
include\AppMem.hpp:10: [medium:warning] constructor does not initialize these fields: m_periodic_timer [cppcoreguidelines-pro-type-member-init,hicpp-member-init]
```

The issue was corrected as follows:

- Uninitialized `AppMem::m_periodic_timer` — The private timer handle was initialized directly to `nullptr`, giving it a defined initial value before it is assigned a timer handle.

Additional Clang-Tidy warnings were reviewed but did not require changes to the firmware. These included checks related to variable initialization, magic numbers, pointer arithmetic, ownership conventions, constant array indexing, and non-const global variables. These checks were suppressed because they did not match the implementation requirements or coding approach used by the project.

The final static analysis configuration was:

```ini
check_tool = 
  cppcheck
  clangtidy

check_flags =
  cppcheck: --enable=all
  cppcheck: --suppress=*:*edge-impulse-sdk/*
  cppcheck: --suppress=*:*model-parameters/*
  cppcheck: --suppress=*:*managed_components/*
  cppcheck: --suppress=missingInclude
  cppcheck: --suppress=missingIncludeSystem

  clangtidy: --checks=-*,bugprone-*,clang-analyzer-*,performance-*,portability-*,cppcoreguidelines-*,-cppcoreguidelines-pro-type-member-init,-cppcoreguidelines-init-variables,-cppcoreguidelines-avoid-magic-numbers,-cppcoreguidelines-pro-bounds-pointer-arithmetic,-cppcoreguidelines-owning-memory,-cppcoreguidelines-pro-bounds-constant-array-index,-cppcoreguidelines-avoid-non-const-global-variables

check_skip_packages = yes
```

The remaining enabled checks focus the analysis on potential bugs, compiler static-analysis findings, performance issues, portability issues, and applicable C++ Core Guidelines while excluding checks that were reviewed and considered unnecessary for this firmware.

## Functional Verification
Test setup: clear baby-cry recordings from YouTube played near the device, run for about one hour. Distance was varied from directly at the microphone out to 360 cm (about 3.6 m). Further tests used background sounds and crowd noise, in different rooms.

| Test | Expected | Result |
|---|---|---|
| Recorded cry, directly at the microphone | "Baby crying" toggle turns on | Detected |
| Recorded cry, up to 360 cm from the microphone | Toggle turns on | Detected |
| Recorded cry with background sounds and crowd noise | Toggle turns on | Detected |
| Recorded cry in different rooms | Toggle turns on | Detected |
| Normal room noise | No change | No false detection |
| Silence | No change | No false detection |
| Cry stops | Toggle turns off | Turned off |
| Higher-pitched speech (head voice rather than chest voice) | No change | Occasional false detections, with both female and male speakers, lasting as long as the high pitch continued |

**Note:** The functional verification results above were obtained before the model-defined confidence threshold of 0.6 was implemented. Although the threshold logic has been verified through native unit testing, functional verification has not yet been repeated on the ESP32-S3 with the updated firmware. Therefore, the effect of the threshold on actual crying detection and false detections has not yet been established.

## Engineering Decisions
| Decision | Reason |
|---|---|
| Shared buffer with a mutex between `detectTask` and `actionTask`, instead of a queue | Passing audio through queues is a hassle compared to a shared buffer protected by a mutex, especially for real-time audio. |
| `feedTask` on core 0, other tasks on core 1 | Spreads the work across both cores so neither is overwhelmed, and keeps the other tasks from affecting `feedTask`. |
| Callback between `AppAudio` and `AppRmaker` | Each class does one job: `AppAudio` handles audio and classification, and `AppRmaker` handles RainMaker. The callback connects them, so the audio code does not depend on RainMaker. This keeps the code modular and readable. |
| Report only when the state changes | Avoids repeated updates and alerts to RainMaker. The serial monitor also only shows output when the state changes. |
| Classify once per second | Reads the incoming audio in a predictable size and keeps the buffer from filling up. One second matches the model's 1-second input window (16000 samples at 16 kHz). |
| Crying requires label 0 with confidence at or above `EI_CLASSIFIER_THRESHOLD` | The model has two labels, `crying` and `noise`. A crying result is accepted only when `crying` has the highest classification score and its confidence is at least 0.6. |
| Audio tasks start only if audio init succeeds | Keeps the firmware from crashing or running into other problems. |
| Reused an existing Edge Impulse model instead of training one | The goal was to run ML on an ESP32-S3 without having to train a model first. The model can be trained further. |
| Edge Impulse model compiled into the firmware | Avoids the delay of loading a model from an external or online source. Classification needs no internet. It also leaves room to add local components, wired to the board or on a local wireless link, that work without the internet either. |

## Limitations
- Detection works without the internet, but the result is only reported through RainMaker, which needs the internet. There is no local alert yet.
- The accuracy figures come from the original project's data and were not measured on this device.
- The model was not retrained or tuned for this device's microphone and AFE setup.
- If an I²S read fails, the driver's sensor task logs an error and retries immediately, with no delay. A timeout error already waits up to 50 ms.
- If audio init fails, the audio tasks do not start. The device still runs RainMaker, but it cannot detect crying.
- If the model sample count is not 16000, `actionTask` logs an error and exits. The other tasks keep running.
- If a task cannot be created in `start()`, the later tasks are not created, and the earlier ones keep running.
- The partition table has only a `factory` app partition and no OTA partitions, so firmware cannot be updated over the air.
- Verification used recordings played through a speaker (YouTube). It was not tested with a real infant.
- Higher-pitched speech (a head voice rather than a chest voice), from both female and male speakers, was occasionally detected as crying. While the pitch stayed high, every classification (once per second) returned "crying".
- The classifier uses a confidence threshold of 0.6. However, high-confidence incorrect classifications may still trigger false detections.
- There is no classification smoothing, so a single incorrect result that meets the detection criteria can change the crying state.

## Future Improvements
- Retrain the model with recordings of higher-pitched speech labeled `noise`, then repeat the false-detection test.
- Add classification smoothing to reduce isolated false detections. However, this may not prevent sustained incorrect classifications.
- Keep RAM and PSRAM usage as low as possible.

<div align="center">
  
**Current memory use (approximate, as observed during testing; not from a saved log)**
| Memory | Used | Free |
|---|---|---|
| PSRAM | about 300 KB | about 8 MB (8 MB chip) |
| Internal RAM | about 200 KB | about 100 KB |
  
</div>

The firmware prints these values every 5 seconds (`app-mem` log).

## References and Acknowledgements
**Acknowledgements**
- Edge Impulse model: [Baby-cry-detector by Mandy Madongyi](https://studio.edgeimpulse.com/public/92154/latest), cloned and used without retraining.

**References**
- [Edge Impulse inferencing SDK (C++)](https://github.com/edgeimpulse/inferencing-sdk-cpp)
- [ESP RainMaker](https://github.com/espressif/esp-rainmaker)
- [Developing IoT Projects with ESP32, 2nd edition (Packt, code repository)](https://github.com/PacktPublishing/Developing-IoT-Projects-with-ESP32-2nd-edition)
- [FreeRTOS iot-reference-esp32, Wi-Fi networking](https://github.com/FreeRTOS/iot-reference-esp32/tree/main/main/networking/wifi)
- [ESP component registry: qrcode](https://components.espressif.com/components/espressif/qrcode)
- [ESP component registry: thewesdev/inmp441](https://components.espressif.com/components/thewesdev/inmp441)
- [INMP441 microphone module (Components101)](https://components101.com/modules/inmp441-mems-omnidirectional-microphone)
