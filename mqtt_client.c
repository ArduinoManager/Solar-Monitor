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

#include "mqtt_client.h"

#include "pico/stdlib.h"

// -----------------------------------------------------------------------------
// Globals
// -----------------------------------------------------------------------------

const char *app_client_id;

const char *app_broker_host;
int app_broker_port;

const char *app_username;
const char *app_password;

bool app_use_ssl;

bool app_verify_ca;
const unsigned char *app_ca_certificate;
size_t app_ca_certificate_len;

const unsigned char *app_client_certificate;
size_t app_client_certificate_len;

const unsigned char *app_client_key;
size_t app_client_key_len;

static mqtt_service_connection_callback_t app_connection_callback;
static mqtt_service_incoming_data_cb_t app_incoming_data_callback;
static const char *app_will_topic;
static const char *app_will_message;

static mqtt_client_t *mqtt_service_client = NULL;

static ip_addr_t mqtt_service_broker_ip;

static struct altcp_tls_config *mqtt_service_tls_config = NULL;

static volatile bool mqtt_service_connected_state = false;
static volatile bool mqtt_service_connecting = false;

// -----------------------------------------------------------------------------
// MQTT incoming message buffer
// -----------------------------------------------------------------------------

static char mqtt_topic[MQTT_TOPIC_MAX_SIZE];
static char mqtt_payload[MQTT_PAYLOAD_MAX];

static uint16_t mqtt_payload_length = 0;

void altcp_mbedtls_set_hostname(struct altcp_tls_config *config, const char *hostname);
void altcp_tls_set_authmode(struct altcp_tls_config *config, int authmode);

// -----------------------------------------------------------------------------
// MQTT publish callback
// -----------------------------------------------------------------------------

static void mqtt_service_publish_request_cb(void *arg, err_t err)
{
    (void)arg;

    if (err != ERR_OK)
    {
        printf("MQTT publish error: %d (%s)\n", err, mqtt_error_string(err));
    }
}

// -----------------------------------------------------------------------------
// MQTT incoming publish callback
// -----------------------------------------------------------------------------

static void mqtt_service_incoming_publish_cb(void *arg, const char *topic, u32_t tot_len)
{
    (void)arg;
    (void)tot_len;

    mqtt_payload_length = 0;

    if (topic != NULL)
    {
        strncpy(mqtt_topic, topic, sizeof(mqtt_topic) - 1);
        mqtt_topic[sizeof(mqtt_topic) - 1] = '\0';
    }
}

// -----------------------------------------------------------------------------
// MQTT incoming data callback
// -----------------------------------------------------------------------------

static void mqtt_service_incoming_data_cb(void *arg, const u8_t *data, u16_t len, u8_t flags)
{
    (void)arg;

    if (data == NULL || len == 0)
        return;

    uint16_t available = MQTT_PAYLOAD_MAX - 1 - mqtt_payload_length;
    uint16_t copy_len = len;

    if (copy_len > available)
        copy_len = available;

    memcpy(mqtt_payload + mqtt_payload_length, data, copy_len);

    mqtt_payload_length += copy_len;
    mqtt_payload[mqtt_payload_length] = '\0';

    if (flags & MQTT_DATA_FLAG_LAST)
    {
        // printf("Topic: [%s] Payload: %s\n", mqtt_topic, mqtt_payload);
        app_incoming_data_callback(mqtt_topic, mqtt_payload);
    }
}

// -----------------------------------------------------------------------------
// MQTT connection callback
// -----------------------------------------------------------------------------

static void mqtt_service_connection_cb(mqtt_client_t *client, void *arg, mqtt_connection_status_t status)
{

    switch (status)
    {
    case MQTT_CONNECT_ACCEPTED:
        printf("MQTT connected successfully!\n");
        mqtt_service_connected_state = true;
        mqtt_service_connecting = false;
        break;

    case MQTT_CONNECT_REFUSED_PROTOCOL_VERSION:
        printf("MQTT connection refused: protocol version\n");
        mqtt_service_connecting = false;
        break;

    case MQTT_CONNECT_REFUSED_IDENTIFIER:
        printf("MQTT connection refused: identifier\n");
        mqtt_service_connecting = false;
        break;

    case MQTT_CONNECT_REFUSED_SERVER:
        printf("MQTT connection refused: server unavailable\n");
        mqtt_service_connecting = false;
        break;

    case MQTT_CONNECT_REFUSED_USERNAME_PASS:
        printf("MQTT connection refused: username/password\n");
        mqtt_service_connecting = false;
        break;

    case MQTT_CONNECT_REFUSED_NOT_AUTHORIZED_:
        printf("MQTT connection refused: NOT AUTHORIZED\n");
        mqtt_service_connecting = false;
        break;

    case MQTT_CONNECT_DISCONNECTED:
        printf("MQTT disconnected\n");

        mqtt_service_connected_state = false;
        mqtt_service_connecting = false;
        break;

    case MQTT_CONNECT_TIMEOUT:
        printf("MQTT connection timeout\n");

        mqtt_service_connected_state = false;
        mqtt_service_connecting = false;
        break;

    default:
        printf("MQTT connection status: %d\n", status);
        mqtt_service_connected_state = false;
        mqtt_service_connecting = false;
        break;
    }

    app_connection_callback(client, arg, status);
}

// -----------------------------------------------------------------------------
// MQTT initialization
// -----------------------------------------------------------------------------

bool mqtt_service_init(const char *client_id, const char *broker_host, int broker_port, const char *username, const char *password,
                       bool use_ssl, bool verify_ca, const unsigned char *ca_certificate, size_t ca_certificate_len,
                       const unsigned char *client_certificate, size_t client_certificate_len, const unsigned char *client_key, size_t client_key_len,
                       const char *will_topic, const char *will_message,
                       mqtt_service_connection_callback_t connection_callback, mqtt_service_incoming_data_cb_t incoming_data_callback)
{
    // -------------------------------------------------------------------------
    // Create MQTT client only once
    // -------------------------------------------------------------------------

    app_client_id = client_id;

    app_use_ssl = use_ssl;
    app_broker_host = broker_host;
    app_broker_port = broker_port;

    app_username = username;
    app_password = password;

    app_verify_ca = verify_ca;
    app_ca_certificate = ca_certificate;
    app_ca_certificate_len = ca_certificate_len;

    app_client_certificate = client_certificate;
    app_client_certificate_len = client_certificate_len;

    app_client_key = client_key;
    app_client_key_len = client_key_len;

    app_connection_callback = connection_callback;
    app_will_topic = will_topic;

    app_will_message = will_message;

    app_incoming_data_callback = incoming_data_callback;

    mqtt_service_client = mqtt_client_new();

    if (mqtt_service_client == NULL)
    {
        printf("Unable to create MQTT client\n");
        return false;
    }

    // -------------------------------------------------------------------------
    // Configure incoming message callbacks
    // -------------------------------------------------------------------------

    mqtt_set_inpub_callback(mqtt_service_client, mqtt_service_incoming_publish_cb, mqtt_service_incoming_data_cb, NULL);

    printf("MQTT client initialized\n");

    return true;
}

// -----------------------------------------------------------------------------
// MQTT connection
// -----------------------------------------------------------------------------

static void mqtt_service_start_connection(void)
{
    // -------------------------------------------------------------------------
    // TLS configuration
    // -------------------------------------------------------------------------

    if (app_use_ssl && mqtt_service_tls_config == NULL)
    {
        if (app_verify_ca)
        {

            if (app_client_certificate != NULL)
            {
                mqtt_service_tls_config = altcp_tls_create_config_client_2wayauth(
                    app_ca_certificate,
                    app_ca_certificate_len,
                    app_client_key,
                    app_client_key_len,
                    NULL,
                    0,
                    app_client_certificate,
                    app_client_certificate_len);
            }
            else
            {
                mqtt_service_tls_config = altcp_tls_create_config_client(app_ca_certificate, app_ca_certificate_len);
            }
        }
        else
        {
            if (app_client_certificate != NULL)
            {
                mqtt_service_tls_config = altcp_tls_create_config_client_2wayauth(
                    NULL,
                    0,
                    app_client_key,
                    app_client_key_len,
                    NULL,
                    0,
                    app_client_certificate,
                    app_client_certificate_len);
            }
            else
            {
                mqtt_service_tls_config = altcp_tls_create_config_client(NULL, 0);
            }
        }

        if (mqtt_service_tls_config == NULL)
        {
            printf("Failed to create TLS configuration\n");
            printf("CA certificate size: %u bytes\n", (unsigned int)app_ca_certificate_len);
            printf("Client certificate size: %u bytes\n", (unsigned int)app_client_certificate_len);
            printf("Client private key size: %u bytes\n", (unsigned int)app_client_key_len);

            mqtt_service_connecting = false;

            return;
        }

        altcp_mbedtls_set_hostname(mqtt_service_tls_config, app_broker_host);

        if (app_verify_ca)
        {
            altcp_tls_set_authmode(mqtt_service_tls_config, MBEDTLS_SSL_VERIFY_REQUIRED);
        }
        else
        {
            altcp_tls_set_authmode(mqtt_service_tls_config, MBEDTLS_SSL_VERIFY_NONE);
        }
    }

    // -------------------------------------------------------------------------
    // MQTT client information
    // -------------------------------------------------------------------------

    struct mqtt_connect_client_info_t client_info;

    memset(&client_info, 0, sizeof(client_info));

    client_info.client_id = app_client_id;
    if (app_client_certificate == NULL)
    {
        client_info.client_user = app_username;
        client_info.client_pass = app_password;
    }
    client_info.tls_config = mqtt_service_tls_config;

    // Keep alive = 60 seconds
    client_info.keep_alive = 60;

    // Last Will
    client_info.will_topic = app_will_topic;

    char message[64];
    snprintf(message, sizeof(message), "[%s] %s", app_client_id, app_will_message);

    client_info.will_msg = message;
    client_info.will_qos = 1;
    client_info.will_retain = 1;

    // -------------------------------------------------------------------------
    // Start asynchronous MQTT connection
    // -------------------------------------------------------------------------

    printf("Connecting to MQTT Broker %s:%d ...\n", app_broker_host, app_broker_port);

    err_t err = mqtt_client_connect(mqtt_service_client, &mqtt_service_broker_ip, app_broker_port, mqtt_service_connection_cb, NULL, &client_info);

    if (err != ERR_OK)
    {
        mqtt_service_connecting = false;

        printf("mqtt_client_connect failed: %d (%s)\n", err, mqtt_error_string(err));
    }
}

// -----------------------------------------------------------------------------
// DNS callback
//
// IMPORTANT:
// Do not call this function dns_found_callback because that name is already
// defined by lwIP as a callback type.
// -----------------------------------------------------------------------------

static void mqtt_service_dns_found_callback(const char *name, const ip_addr_t *ipaddr, void *arg)
{
    (void)arg;

    if (ipaddr == NULL)
    {
        printf("DNS resolution failed: %s\n", name);

        mqtt_service_connecting = false;

        return;
    }

    mqtt_service_broker_ip = *ipaddr;

    printf("Broker resolved: %s -> %s\n", name, ipaddr_ntoa(&mqtt_service_broker_ip));

    mqtt_service_start_connection();
}

// -----------------------------------------------------------------------------
// MQTT connect
// -----------------------------------------------------------------------------

bool mqtt_service_connect(void)
{
    if (mqtt_service_client == NULL)
    {
        printf("MQTT client is NULL\n");
        return false;
    }

    if (mqtt_service_connected_state)
    {
        return true;
    }

    if (mqtt_service_connecting)
    {
        return false;
    }

    // -------------------------------------------------------------------------
    // Start connection process
    // -------------------------------------------------------------------------

    mqtt_service_connecting = true;
    mqtt_service_connected_state = false;

    // -------------------------------------------------------------------------
    // Try to interpret BROKER_ADDRESS as an IP address
    // -------------------------------------------------------------------------

    if (ipaddr_aton(app_broker_host, &mqtt_service_broker_ip))
    {
        // BROKER_ADDRESS is already an IP address
        printf("Broker address: %s\n", app_broker_host);

        mqtt_service_start_connection();

        return true;
    }

    // -------------------------------------------------------------------------
    // BROKER_ADDRESS is a hostname
    // -------------------------------------------------------------------------

    printf("Resolving broker hostname: %s\n", app_broker_host);

    err_t err = dns_gethostbyname(app_broker_host, &mqtt_service_broker_ip, mqtt_service_dns_found_callback, NULL);

    if (err == ERR_OK)
    {
        // DNS result was available immediately
        printf("Broker resolved to: %s\n", ipaddr_ntoa(&mqtt_service_broker_ip));

        mqtt_service_start_connection();

        return true;
    }

    if (err == ERR_INPROGRESS)
    {
        // DNS query is running asynchronously.
        // mqtt_service_dns_found_callback() will start MQTT when it completes.
        return true;
    }

    mqtt_service_connecting = false;

    printf("DNS lookup failed: %d (%s)\n", err, mqtt_error_string(err));

    return false;
}

// -----------------------------------------------------------------------------
// MQTT connection state
// -----------------------------------------------------------------------------

bool mqtt_service_is_connected(void)
{
    return mqtt_service_connected_state;
}

// -----------------------------------------------------------------------------
// MQTT publish helper
// -----------------------------------------------------------------------------

err_t mqtt_service_publish(const char *topic, const char *payload, uint8_t qos, bool retain)
{
    if (!mqtt_service_connected_state)
    {
        printf("MQTT publish skipped: not connected\n");
        return ERR_CONN;
    }

    if (mqtt_service_connecting)
    {
        printf("MQTT publish skipped: connecting\n");
        return ERR_CONN;
    }

    if (mqtt_service_client == NULL)
    {
        printf("MQTT publish skipped: client is NULL\n");
        return ERR_CONN;
    }

    if (topic == NULL || payload == NULL)
    {
        printf("MQTT publish skipped: invalid topic or payload\n");
        return ERR_ARG;
    }

    err_t err = mqtt_publish(mqtt_service_client, topic, payload, (u16_t)strlen(payload), qos, retain, mqtt_service_publish_request_cb, NULL);

    if (err != ERR_OK)
    {
        printf("MQTT publish failed: topic='%s', payload='%s', err=%d (%s)\n", topic, payload, err, mqtt_error_string(err));
    }
    return err;
}

err_t mqtt_service_subscribe(const char *topic, u8_t qos, mqtt_request_cb_t cb, void *arg)
{
    return mqtt_subscribe(mqtt_service_client, topic, qos, cb, arg);
}