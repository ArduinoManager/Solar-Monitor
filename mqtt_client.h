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
#ifndef MQTT_CLIENT_H
#define MQTT_CLIENT_H

#include <stdbool.h>
#include <stdint.h>

#include "pico/stdlib.h"
#include "lwip/ip_addr.h"
#include "lwip/apps/mqtt.h"
#include "lwip/dns.h"
#include "lwip/altcp_tls.h"


#define MQTT_TOPIC_MAX_SIZE 128
#define MQTT_PAYLOAD_MAX 256

// -----------------------------------------------------------------------------
// MQTT error string
// -----------------------------------------------------------------------------

static const char *mqtt_error_string(err_t err)
{
    switch (err)
    {
    case ERR_OK:
        return "ERR_OK";
    case ERR_MEM:
        return "ERR_MEM";
    case ERR_BUF:
        return "ERR_BUF";
    case ERR_TIMEOUT:
        return "ERR_TIMEOUT";
    case ERR_RTE:
        return "ERR_RTE";
    case ERR_INPROGRESS:
        return "ERR_INPROGRESS";
    case ERR_VAL:
        return "ERR_VAL";
    case ERR_WOULDBLOCK:
        return "ERR_WOULDBLOCK";
    case ERR_USE:
        return "ERR_USE";
    case ERR_ALREADY:
        return "ERR_ALREADY";
    case ERR_ISCONN:
        return "ERR_ISCONN";
    case ERR_CONN:
        return "ERR_CONN";
    case ERR_IF:
        return "ERR_IF";
    case ERR_ABRT:
        return "ERR_ABRT";
    case ERR_RST:
        return "ERR_RST";
    case ERR_CLSD:
        return "ERR_CLSD";
    case ERR_ARG:
        return "ERR_ARG";
    default:
        return "UNKNOWN";
    }
}

typedef void (*mqtt_service_connection_callback_t)(mqtt_client_t *client, void *arg, mqtt_connection_status_t status);
typedef void (*mqtt_service_incoming_data_cb_t)(const char *topic, const char *payload);

bool mqtt_service_init(const char *client_id, const char *broker_host, int broker_port, const char *username, const char *password,
                       bool use_ssl, bool verify_ca, const unsigned char *ca_certificate, size_t ca_certificate_len,
                       const unsigned char *client_certificate, size_t client_certificate_len, const unsigned char *client_key, size_t client_key_len,
                       const char *will_topic, const char *will_message,
                       mqtt_service_connection_callback_t connection_callback, mqtt_service_incoming_data_cb_t incoming_data_callback);
bool mqtt_service_connect(void);
bool mqtt_service_is_connected(void);
err_t mqtt_service_publish(const char *topic, const char *payload, uint8_t qos, bool retain);
err_t mqtt_service_subscribe(const char *topic, u8_t qos, mqtt_request_cb_t cb, void *arg);

#endif