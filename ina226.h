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

#ifndef INA226_H
#define INA226_H

#include <stdbool.h>
#include <stdint.h>

#include "hardware/i2c.h"

// Default configuration
#define INA226_DEFAULT_SHUNT_RESISTANCE_OHMS    0.1f
#define INA226_CURRENT_LSB                      0.0001f
#define INA226_CALIBRATION_FACTOR               0.00512f
#define INA226_DEFAULT_VOLTAGE_GAIN             1.0f
#define INA226_DEFAULT_VOLTAGE_OFFSET           0.0f
#define INA226_DEFAULT_AVERAGING                INA226_AVERAGING_4

// INA226 I2C addresses
#define INA226_ADDRESS_DEFAULT                  0x40

// Register addresses
#define INA226_REG_CONFIGURATION                0x00
#define INA226_REG_SHUNT_VOLTAGE                0x01
#define INA226_REG_BUS_VOLTAGE                  0x02
#define INA226_REG_POWER                        0x03
#define INA226_REG_CALIBRATION                  0x05
#define INA226_REG_MASK_ENABLE                  0x06
#define INA226_REG_MANUFACTURER_ID              0xFE
#define INA226_REG_DIE_ID                       0xFF

// Device identification
#define INA226_MANUFACTURER_ID                  0x5449
#define INA226_DIE_ID                           0x2260

// Conversion-ready flag
#define INA226_CONVERSION_READY_FLAG            (1u << 3)

// I2C transaction timeout
#define INA226_I2C_TIMEOUT_US                   10000

typedef enum {
    INA226_AVERAGING_1 = 0,
    INA226_AVERAGING_4,
    INA226_AVERAGING_16,
    INA226_AVERAGING_64,
    INA226_AVERAGING_128,
    INA226_AVERAGING_256,
    INA226_AVERAGING_512,
    INA226_AVERAGING_1024
} ina226_averaging_t;

typedef enum {
    INA226_CONVERSION_TIME_140US = 0,
    INA226_CONVERSION_TIME_204US,
    INA226_CONVERSION_TIME_332US,
    INA226_CONVERSION_TIME_588US,
    INA226_CONVERSION_TIME_1100US,
    INA226_CONVERSION_TIME_2116US,
    INA226_CONVERSION_TIME_4156US,
    INA226_CONVERSION_TIME_8244US
} ina226_conversion_time_t;

typedef enum {
    INA226_OK = 0,
    INA226_ERROR_INVALID_ARGUMENT,
    INA226_ERROR_I2C,
    INA226_ERROR_DEVICE,
    INA226_ERROR_NOT_INITIALIZED
} ina226_status_t;

typedef struct {
    float shunt_resistance_ohms;
    float voltage_gain;
    float voltage_offset;
    ina226_averaging_t averaging;
    ina226_conversion_time_t bus_conversion_time;
    ina226_conversion_time_t shunt_conversion_time;
} ina226_config_t;

typedef struct {
    float bus_voltage;
    float shunt_voltage;
    float current;
    float power;
} ina226_measurement_t;

typedef struct {
    i2c_inst_t *i2c;
    uint8_t address;
    ina226_config_t config;
    uint16_t configuration_register;
    float current_lsb;
    bool initialized;
} ina226_t;

// Initialize one INA226 device.
// The I2C controller must already be initialized by the application.
// Passing NULL as config selects the default configuration.
ina226_status_t ina226_init(ina226_t *device, i2c_inst_t *i2c, uint8_t address, const ina226_config_t *config);

// Start a single-shot shunt and bus voltage conversion.
ina226_status_t ina226_start_conversion(ina226_t *device);

// Check whether the current conversion has completed.
// The conversion-ready flag is cleared when this function reads the register.
ina226_status_t ina226_conversion_ready(ina226_t *device, bool *ready);

// Read the results of the last completed conversion.
ina226_status_t ina226_read_measurement(ina226_t *device, ina226_measurement_t *measurement);

// Change software voltage calibration.
ina226_status_t ina226_set_voltage_calibration(ina226_t *device, float gain, float offset);

// Change the shunt resistance used for current calculation.
ina226_status_t ina226_set_shunt_resistance(ina226_t *device, float resistance_ohms);

// Convert a status code into a readable string.
const char *ina226_status_string(ina226_status_t status);

#endif
