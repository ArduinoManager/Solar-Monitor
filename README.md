# Solar-Monitor

This project contains the demo firmware (for Pico 2 / 2 W) used in the Instructable **MQTT Manager: Monitor and Control a Solar-Powered IoT Station With Raspberry Pi Pico W** ([Read Instructable](https://www.instructables.com/MQTT-Manager-Monitor-and-Control-a-Solar-Powered-I)) to demonstrate some of the features provided by **MQTT Manager**.

**MQTT Manager** is an application for iPhone, iPad, Mac, and Apple Watch that lets you monitor and control devices communicating through MQTT.

Instead of developing a dedicated application for every IoT project, you can use MQTT Manager to build your own Scene. Simply connect to an MQTT broker, add and configure Widgets, and organize them into Scenes and Pages.

**MQTT Manager is available on the App Store:**

- [iPhone, iPad, Apple Watch – MQTT Manager](https://apps.apple.com/app/id1329172136)
- [Mac - MQTT Manager](https://apps.apple.com/app/id1329172136)

MQTT Manager is a paid application. Please check the App Store listing for current pricing and availability in your region.

## Requirements

1) Visual Studio Code
2) Raspberry Pi Pico offcial Extension 


## Downloading and opening the project

1) Open a terminal and enter this command

`sudo git clone https://github.com/ArduinoManager/MQTTDataSeries.git ./solar-monitor`

2) Open the solar-monitor folder with Visual Studio Code and if prompted answer yes to import the project.


## How to switch between Pico and Pico 2 W

The project is created for Pico 2 W but you can switch it to Pico W:

1) Click in the side bar on Raspberry Pi Pico Extension 
2) Switch Board
3) Select pico_w

## How to compile and run it

1. Open `password.h`.
2. Replace `<network_sid>` with the SSID of the Wi-Fi network you want the device to connect to.
3. Replace `<network_password>` with the password of that Wi-Fi network.
4. Replace `<device_user>` with the username used to connect to the MQTT broker.
5. Replace `<device_password>` with the password associated with that MQTT broker username.
6. Select **Run → Start Debugging** to debug the firmware, or **Run → Run Without Debugging** to run it without debugging.

## How the firmware works

The firmware running on the Raspberry Pi Pico W / 2 W performs three main tasks:

- Acquires voltage and current measurements from the three INA226 modules.
- Publishes the measurements to the MQTT broker over Wi-Fi.
- Monitors the Wi-Fi and MQTT connections and automatically attempts to restore them if they are interrupted.

### Initializing the hardware and connections

At startup, the firmware initializes the I²C interface and the three INA226 measurement modules:

- **Panel:** measures the solar panel output.
- **Battery:** measures the battery voltage and charging/discharging current.
- **Load:** measures the voltage and current supplied to the IoT device.

The sensors are connected to the Pico W through the I²C interface.

The firmware then initializes Wi-Fi and attempts to connect to the configured network. It also generates a unique MQTT client ID using the Pico W's unique board identifier.

Once Wi-Fi is available, the firmware connects to the configured MQTT broker using the credentials defined in the configuration file.

When the MQTT connection is established, the device publishes a retained message to `SolarMonitor/device` indicating that it is connected. It also subscribes to `SolarMonitor/command` to receive measurement requests.

### Acquiring measurements

The firmware performs a measurement cycle immediately after startup and then periodically, every 60 seconds.

To keep the measurements as synchronized as possible, it starts a conversion on all available INA226 modules before reading their results. It then waits for the conversions to complete and reads the measurements from each sensor.

For every measurement point, the firmware acquires:

- Bus voltage, expressed in volts (V).
- Current, expressed in amperes (A).

The measurement results are also printed to the serial output, which is useful when debugging the device.

### Publishing data through MQTT

Each measurement is published as a separate MQTT message using the `SolarMonitor/` topic prefix.

The firmware uses the following topics:

| Topic | Description |
|---|---|
| `SolarMonitor/panel/v` | Solar panel voltage |
| `SolarMonitor/panel/c` | Solar panel current |
| `SolarMonitor/battery/v` | Battery voltage |
| `SolarMonitor/battery/c` | Battery current |
| `SolarMonitor/load/v` | Load voltage |
| `SolarMonitor/load/c` | Load current |

The last part of each topic identifies the measured quantity: `v` for voltage and `c` for current.

Measurements are published with QoS 1 and retained, allowing MQTT clients subscribing later to receive the latest available value.

If the MQTT connection is temporarily unavailable, the firmware keeps the latest acquired measurements pending and publishes them when the connection is restored.

### Triggering a manual measurement

In addition to periodic measurements, the firmware supports measurement requests through MQTT.

When it receives a message with payload `1` on `SolarMonitor/command`, it schedules a new measurement cycle. The main program loop then performs the acquisition and publishes the results, just as it does for a periodic measurement.

This allows MQTT Manager to trigger an immediate update using a Push Button Widget.

### Monitoring the device connection

The firmware uses the MQTT Last Will and Testament (LWT) mechanism to report unexpected disconnections.

The broker is configured to publish the retained message `disconnected` to `SolarMonitor/device` if the Pico W unexpectedly loses its MQTT connection.

When the device successfully reconnects, it publishes a new retained message containing its client ID followed by `connected`.

This allows MQTT Manager to monitor whether the device is connected to the broker.