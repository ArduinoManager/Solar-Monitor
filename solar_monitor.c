/*
  Test program for MQTT Manager using Raspberry Pico W / 2W


  Author: Fabrizio Boco - fabboco@gmail.com

  Version: 1.0

  09/12/2026

  All rights reserved

*/

/*

  This sketch (“The Software”) and the related documentation (“The Documentation”) are supplied to you
  by the Author in consideration of your agreement to the following terms, and your use or installation of The Software and the use of The Documentation
  constitutes acceptance of these terms.
  If you do not agree with these terms, please do not use or install The Software.
  The Author grants you a personal, non-exclusive license, under author's copyrights in this original software, to use The Software.
  Except as expressly stated in this notice, no other rights or licenses, express or implied, are granted by the Author, including but not limited to any
  patent rights that may be infringed by your derivative works or by other works in which The Software may be incorporated.
  The Software and the Documentation are provided by the Author on an "AS IS" basis.  THE AUTHOR MAKES NO WARRANTIES, EXPRESS OR IMPLIED, INCLUDING WITHOUT
  LIMITATION THE IMPLIED WARRANTIES OF NON-INFRINGEMENT, MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE, REGARDING THE SOFTWARE OR ITS USE AND OPERATION
  ALONE OR IN COMBINATION WITH YOUR PRODUCTS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY SPECIAL, INDIRECT, INCIDENTAL OR CONSEQUENTIAL DAMAGES (INCLUDING,
  BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) ARISING IN ANY WAY OUT OF THE USE,
  REPRODUCTION AND MODIFICATION OF THE SOFTWARE AND OR OF THE DOCUMENTATION, HOWEVER CAUSED AND WHETHER UNDER THEORY OF CONTRACT, TORT (INCLUDING NEGLIGENCE),
  STRICT LIABILITY OR OTHERWISE, EVEN IF THE AUTHOR HAS BEEN ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
*/
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include "hardware/i2c.h"
#include "pico/stdlib.h"
#include "pico/cyw43_arch.h"
#include "pico/unique_id.h"

#include "ina226.h"
#include "mqtt_client.h"
#include "passwords.h"

// -----------------------------------------------------------------------------
// Hardware configuration
// -----------------------------------------------------------------------------

// I2C configuration
#define I2C_PORT i2c0
#define I2C_SDA_PIN 4
#define I2C_SCL_PIN 5
#define I2C_FREQUENCY 400000

// INA226 configuration
#define INA226_COUNT 3
#define INA226_ADDRESS_PANEL 0x44
#define INA226_ADDRESS_BATTERY 0x41
#define INA226_ADDRESS_LOAD 0x40

// -----------------------------------------------------------------------------
// MQTT configuration
// -----------------------------------------------------------------------------

static char mqtt_client_id[32];

#define BROKER_ADDRESS "192.168.1.100"
#define BROKER_PORT 1883

// -----------------------------------------------------------------------------
// MQTT topics
// -----------------------------------------------------------------------------

#define TOPIC_BASE "SolarMonitor/"

#define WILL_TOPIC TOPIC_BASE "device"
#define PANEL_TOPIC "panel"
#define BATTERY_TOPIC "battery"
#define LOAD_TOPIC "load"

#define COMMAND_TOPIC TOPIC_BASE "command"

// -----------------------------------------------------------------------------
// Timing configuration
// -----------------------------------------------------------------------------

#define WIFI_RECONNECT_INTERVAL 5000000
#define MQTT_RECONNECT_INTERVAL 5000000

#define MEASUREMENT_INTERVAL_MS 60000
#define CONVERSION_TIMEOUT_MS 1000
#define CONVERSION_POLL_INTERVAL_MS 1

// -----------------------------------------------------------------------------
// Globals
// -----------------------------------------------------------------------------

static uint64_t last_wifi_reconnect_time = 0;
static uint64_t last_mqtt_reconnect_time = 0;
static bool wifi_was_connected = false;

static ina226_t sensors[INA226_COUNT];
static const uint8_t sensor_addresses[INA226_COUNT] = {
    INA226_ADDRESS_PANEL,
    INA226_ADDRESS_BATTERY,
    INA226_ADDRESS_LOAD};
static const char *sensor_names[INA226_COUNT] = {
    "Panel  ",
    "Battery",
    "Load   "};

typedef enum
{
    SENSOR_PANEL = 0,
    SENSOR_BATTERY,
    SENSOR_LOAD
} sensor_index_t;

static bool sensor_available[INA226_COUNT] = {false};
static bool measurement_available[INA226_COUNT] = {false};
static ina226_measurement_t measurements[INA226_COUNT];

static uint64_t last_measurement_time = 0;
static bool measurements_pending = false;
static bool manual_measurement_requested = false;

// -----------------------------------------------------------------------------
// Function declarations
// -----------------------------------------------------------------------------

static bool init_wifi(void);
static bool connect_to_wifi(void);
static bool wifi_is_connected(void);
static void init_hardware(void);

void mqtt_connection_callback(mqtt_client_t *client, void *arg, mqtt_connection_status_t status);
void mqtt_incoming_data_callback(const char *topic, const char *payload);

static bool acquire_measurements(void);

static bool publish_measurements(void);
static bool publish_sensor_measurement(sensor_index_t sensor, const char *measurement_name, float value);

// -----------------------------------------------------------------------------
// Main
// -----------------------------------------------------------------------------

int main(void)
{
    stdio_init_all();

    printf("\n");
    printf("=============================\n");
    printf("Pico MQTT Example\n");
    printf("=============================\n");

    init_hardware();

    // -------------------------------------------------------------------------
    // WiFi initialization
    // -------------------------------------------------------------------------

    if (!init_wifi())
    {
        printf("WiFi initialization failed\n");

        while (true)
        {
            sleep_ms(1000);
        }
    }

    // -------------------------------------------------------------------------
    // Initial WiFi connection
    // -------------------------------------------------------------------------

    if (connect_to_wifi())
    {
        wifi_was_connected = true;
    }
    else
    {
        printf("Initial WiFi connection failed. Will retry automatically.\n");
    }

    last_wifi_reconnect_time = time_us_64();

    // -------------------------------------------------------------------------
    // MQTT initialization
    // -------------------------------------------------------------------------

    pico_unique_board_id_t board_id;
    pico_get_unique_board_id(&board_id);
    snprintf(mqtt_client_id, sizeof(mqtt_client_id), "SolarMonitor-%02X%02X%02X%02X%02X%02X%02X%02X",
             board_id.id[0], board_id.id[1], board_id.id[2], board_id.id[3], board_id.id[4], board_id.id[5], board_id.id[6], board_id.id[7]);

    if (!mqtt_service_init(mqtt_client_id, BROKER_ADDRESS, BROKER_PORT, BROKER_USER, BROKER_PASSWORD,
                           false, false, NULL, 0,
                           NULL, 0, NULL, 0,
                           WILL_TOPIC, "disconnected",
                           mqtt_connection_callback, mqtt_incoming_data_callback))
    {
        printf("MQTT initialization failed\n");

        while (true)
        {
            sleep_ms(1000);
        }
    }

    // -------------------------------------------------------------------------
    // Start MQTT connection if WiFi is available
    // -------------------------------------------------------------------------

    if (wifi_was_connected)
    {
        mqtt_service_connect();
    }

    last_mqtt_reconnect_time = time_us_64();

    // -------------------------------------------------------------------------
    // Main loop
    // -------------------------------------------------------------------------

    bool first_measurement = true;

    while (true)
    {
        // ---------------------------------------------------------------------
        // Service CYW43/lwIP
        // ---------------------------------------------------------------------

        cyw43_arch_poll();

        uint64_t now = time_us_64();
        bool wifi_connected = wifi_is_connected();

        // ---------------------------------------------------------------------
        // WiFi disconnection detection
        // ---------------------------------------------------------------------

        if (wifi_was_connected && !wifi_connected)
        {
            printf("WiFi connection lost\n");

            wifi_was_connected = false;
            last_wifi_reconnect_time = 0;
        }

        // ---------------------------------------------------------------------
        // WiFi reconnection
        // ---------------------------------------------------------------------

        if (!wifi_connected && (now - last_wifi_reconnect_time >= WIFI_RECONNECT_INTERVAL))
        {
            last_wifi_reconnect_time = now;

            if (connect_to_wifi())
            {
                printf("WiFi connection restored\n");

                wifi_was_connected = true;

                // -------------------------------------------------------------
                // Restart MQTT connection
                // -------------------------------------------------------------

                last_mqtt_reconnect_time = time_us_64();

                mqtt_service_connect();
            }
        }

        // ---------------------------------------------------------------------
        // MQTT reconnection
        // ---------------------------------------------------------------------

        if (wifi_is_connected() && !mqtt_service_is_connected())
        {
            now = time_us_64();

            if ((now - last_mqtt_reconnect_time) >= MQTT_RECONNECT_INTERVAL)
            {
                last_mqtt_reconnect_time = now;

                printf("MQTT disconnected. Reconnecting...\n");

                mqtt_service_connect();
            }
        }

        // ---------------------------------------------------------------------
        // Measurement acquisition
        // ---------------------------------------------------------------------

        if (manual_measurement_requested || first_measurement || (now - last_measurement_time) >= ((uint64_t)MEASUREMENT_INTERVAL_MS * 1000))
        {
            manual_measurement_requested = false;
            first_measurement = false;
            last_measurement_time = time_us_64();

            if (acquire_measurements())
            {
                measurements_pending = true;
            }
        }

        // ---------------------------------------------------------------------
        // Publish the latest measurements when MQTT is connected
        // ---------------------------------------------------------------------

        if (mqtt_service_is_connected() && measurements_pending)
        {
            if (publish_measurements())
            {
                measurements_pending = false;
            }
        }

        sleep_ms(100);
    }

    return 0;
}

// -----------------------------------------------------------------------------
// WiFi
// -----------------------------------------------------------------------------

/*
 * Initializes the CYW43 driver and enables WiFi station mode.
 */

static bool init_wifi(void)
{
    printf("Initializing WiFi...\n");

    if (cyw43_arch_init())
    {
        printf("CYW43 initialization failed\n");
        return false;
    }

    cyw43_arch_enable_sta_mode();

    printf("WiFi initialized\n");

    return true;
}

/*
 * Attempts to connect to the configured WiFi network.
 *
 * Returns:
 *     true  if the connection succeeds
 *     false if the connection fails
 */

static bool connect_to_wifi(void)
{
    printf("Connecting to WiFi...\n");

    int err = cyw43_arch_wifi_connect_timeout_ms(WIFI_SSID, WIFI_PASSWORD, CYW43_AUTH_WPA2_AES_PSK, 10000);

    if (err != 0)
    {
        printf("WiFi connection failed: %d\n", err);
        return false;
    }

    printf("WiFi connected!\n");
    printf("IP address: %s\n", ip4addr_ntoa(netif_ip4_addr(netif_list)));

    return true;
}

/*
 * Checks whether the WiFi interface is connected.
 */

static bool wifi_is_connected(void)
{
    return cyw43_tcpip_link_status(&cyw43_state, CYW43_ITF_STA) == CYW43_LINK_UP;
}

// -----------------------------------------------------------------------------
// Hardware initialization
// -----------------------------------------------------------------------------

/*
 * Initializes the hardware peripherals used by the application.
 */

static void init_hardware(void)
{
    i2c_init(I2C_PORT, I2C_FREQUENCY);

    gpio_set_function(I2C_SDA_PIN, GPIO_FUNC_I2C);
    gpio_set_function(I2C_SCL_PIN, GPIO_FUNC_I2C);

    gpio_pull_up(I2C_SDA_PIN);
    gpio_pull_up(I2C_SCL_PIN);

    printf("I2C initialized: SDA=%d, SCL=%d, frequency=%d Hz\n", I2C_SDA_PIN, I2C_SCL_PIN, I2C_FREQUENCY);

    ina226_config_t config = {
        .shunt_resistance_ohms = INA226_DEFAULT_SHUNT_RESISTANCE_OHMS,
        .voltage_gain = INA226_DEFAULT_VOLTAGE_GAIN,
        .voltage_offset = INA226_DEFAULT_VOLTAGE_OFFSET,
        .averaging = INA226_DEFAULT_AVERAGING,
        .bus_conversion_time = INA226_CONVERSION_TIME_1100US,
        .shunt_conversion_time = INA226_CONVERSION_TIME_1100US};

    printf("--------------------------------------\n");

    for (int i = 0; i < INA226_COUNT; i++)
    {
        ina226_status_t status = ina226_init(&sensors[i], I2C_PORT, sensor_addresses[i], &config);
        if (status == INA226_OK)
        {
            sensor_available[i] = true;
            printf("%s INA226 initialized at address 0x%02X\n", sensor_names[i], sensor_addresses[i]);
        }
        else
        {
            sensor_available[i] = false;
            printf("%s INA226 initialization failed at address 0x%02X: %s\n", sensor_names[i], sensor_addresses[i], ina226_status_string(status));
        }
    }

    // -----------------------------------------------------------------------------
    // This values are to calibrate the values measured by each sensor
    //
    // Starts with INA226_DEFAULT_SHUNT_RESISTANCE_OHMS value
    // -----------------------------------------------------------------------------

    ina226_set_shunt_resistance(&sensors[SENSOR_BATTERY], INA226_DEFAULT_SHUNT_RESISTANCE_OHMS);
    ina226_set_shunt_resistance(&sensors[SENSOR_LOAD], INA226_DEFAULT_SHUNT_RESISTANCE_OHMS);

    printf("--------------------------------------\n");
}

// -----------------------------------------------------------------------------
// MQTT callbacks
// -----------------------------------------------------------------------------

/*
 * Called when the MQTT connection status changes.
 *
 * Publishes the initial device state when the broker accepts the connection.
 */

void mqtt_connection_callback(mqtt_client_t *client, void *arg, mqtt_connection_status_t status)
{
    if (status == MQTT_CONNECT_ACCEPTED)
    {
        err_t err;

        // ---------------------------------------------------------------------
        // Publish initial state
        // ---------------------------------------------------------------------

        char message[64];
        snprintf(message, sizeof(message), "[%s] connected", mqtt_client_id);

        err = mqtt_service_publish(WILL_TOPIC, message, 1, true);
        if (err != ERR_OK)
        {
            printf("MQTT initial publish failed: %d (%s)\n", err, mqtt_error_string(err));
        }

        // ---------------------------------------------------------------------
        // Subscriptions
        // ---------------------------------------------------------------------

        err = mqtt_service_subscribe(COMMAND_TOPIC, 1, NULL, NULL);
        if (err != ERR_OK)
        {
            printf("MQTT subscription failed: %d (%s)\n", err, mqtt_error_string(err));
        }
    }
}

/*
 * Called when an MQTT message is received.
 *
 * Parameters:
 *     topic   MQTT topic
 *     payload Received message payload
 *
 * Sensor acquisition is deliberately not performed here.
 * The callback only requests a measurement; the main loop handles it.
 */

void mqtt_incoming_data_callback(const char *topic, const char *payload)
{
    if (topic == NULL || payload == NULL)
        return;

    printf("Topic: [%s] Payload: %s\n", topic, payload);

    if (strcmp(topic, COMMAND_TOPIC) == 0 && strcmp(payload, "1") == 0)
    {
        printf("Manual measurement requested\n");
        manual_measurement_requested = true;
    }
}

// -----------------------------------------------------------------------------
// Measurement functions
// -----------------------------------------------------------------------------

static bool acquire_measurements(void)
{
    bool conversion_started[INA226_COUNT] = {false};
    bool conversion_completed[INA226_COUNT] = {false};
    bool conversion_valid[INA226_COUNT] = {false};

    int active_sensors = 0;

    // Start conversions on all available sensors.

    for (int i = 0; i < INA226_COUNT; i++)
    {
        measurement_available[i] = false;

        if (!sensor_available[i])
        {
            continue;
        }

        ina226_status_t status = ina226_start_conversion(&sensors[i]);

        if (status == INA226_OK)
        {
            conversion_started[i] = true;
            active_sensors++;
        }
        else
        {
            printf("%s conversion start failed: %s\n", sensor_names[i], ina226_status_string(status));
        }
    }

    if (active_sensors == 0)
    {
        printf("No available INA226 sensors\n");
        return false;
    }

    // Wait until all successfully started conversions have completed.

    absolute_time_t timeout = make_timeout_time_ms(CONVERSION_TIMEOUT_MS);
    bool all_completed = false;

    while (!all_completed && !time_reached(timeout))
    {
        all_completed = true;

        for (int i = 0; i < INA226_COUNT; i++)
        {
            if (!conversion_started[i] || conversion_completed[i])
            {
                continue;
            }

            bool ready = false;
            ina226_status_t status = ina226_conversion_ready(&sensors[i], &ready);

            if (status != INA226_OK)
            {
                printf("%s conversion status read failed: %s\n", sensor_names[i], ina226_status_string(status));
                conversion_completed[i] = true;
                continue;
            }

            if (ready)
            {
                conversion_completed[i] = true;
                conversion_valid[i] = true;
            }
            else
            {
                all_completed = false;
            }
        }

        if (!all_completed)
        {
            cyw43_arch_poll();
            sleep_ms(CONVERSION_POLL_INTERVAL_MS);
        }
    }

    bool measurements_available = false;

    // Read measurements only from successfully completed conversions.

    printf("..........................\n");

    for (int i = 0; i < INA226_COUNT; i++)
    {
        if (!conversion_started[i])
        {
            continue;
        }

        if (!conversion_completed[i])
        {
            printf("%s conversion timed out\n", sensor_names[i]);
            continue;
        }

        if (!conversion_valid[i])
        {
            continue;
        }

        ina226_status_t status = ina226_read_measurement(&sensors[i], &measurements[i]);

        if (status == INA226_OK)
        {
            measurement_available[i] = true;
            measurements_available = true;

            printf("> %s: %.3f V, %.3f A, shunt: %.3f mV, %.3f W\n", sensor_names[i], measurements[i].bus_voltage, measurements[i].current, measurements[i].shunt_voltage * 1000.0f, measurements[i].power);
        }
        else
        {
            printf("%s measurement read failed: %s\n", sensor_names[i], ina226_status_string(status));
        }
    }

    return measurements_available;
}

static bool publish_measurements(void)
{
    bool success = true;

    for (int i = 0; i < INA226_COUNT; i++)
    {
        if (!measurement_available[i])
        {
            continue;
        }

        if (!publish_sensor_measurement((sensor_index_t)i, "v", measurements[i].bus_voltage))
        {
            success = false;
        }

        if (!publish_sensor_measurement((sensor_index_t)i, "c", measurements[i].current))
        {
            success = false;
        }
    }

    return success;
}

static bool publish_sensor_measurement(sensor_index_t sensor, const char *measurement_name, float value)
{
    char topic[96];
    char payload[32];

    const char *sensor_topic = sensor == SENSOR_PANEL ? PANEL_TOPIC : sensor == SENSOR_BATTERY ? BATTERY_TOPIC
                                                                                               : LOAD_TOPIC;

    snprintf(topic, sizeof(topic), "%s%s/%s", TOPIC_BASE, sensor_topic, measurement_name);
    snprintf(payload, sizeof(payload), "%.3f", value);

    // printf("\tPublish to: %s value: %s\n", topic, payload);

    err_t result = mqtt_service_publish(topic, payload, 1, true);
    if (result != ERR_OK)
    {
        printf("\tUnable to publish %s: %d\n", topic, result);
        return false;
    }

    return true;
}