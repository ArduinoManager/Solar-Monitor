# Solar-Monitor

This project contains the demo firmware (for Pico 2 / 2 W) used in the Instructable **MQTT Manager: Monitor and Control a Solar-Powered IoT Station With Raspberry Pi Pico W** ([temporary link] https://www.instructables.com/editor/E9XVIRVMX82SSLB) to demonstrate some of the features provided by **MQTT Manager**.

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
3) Select pico

## How to compile and run it

1) Open password.h
2) Replace <network_sid> with the SSID of the Wi-Fi network you want the device to connect to.
3) Replace <network_password> with the network password of the Wi-Fi network.
4) Replace <device_user> with the username used to connect to the MQTT broker.
5) Replace <device_password> with the password associated with that MQTT broker username.
6) Run -> Start Debugging, to debbug the firmare or Run -> Run Without Debugging to only run it

