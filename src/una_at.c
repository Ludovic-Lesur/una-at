/*
 * una_at.c
 *
 *  Created on: 07 dec. 2024
 *      Author: Ludo
 */

#include "una_at.h"

#ifndef UNA_AT_DISABLE_FLAGS_FILE
#include "una_at_flags.h"
#endif
#ifndef EMBEDDED_UTILS_DISABLE_FLAGS_FILE
#include "embedded_utils_flags.h"
#endif
#include "at_master.h"
#include "at_slave.h"
#include "error.h"
#include "maths.h"
#include "parser.h"
#include "strings.h"
#include "swreg.h"
#include "types.h"
#include "una.h"

#ifndef UNA_AT_DISABLE

/*** UNA AT local macros ***/

#ifdef UNA_AT_MODE_MASTER
#define UNA_AT_COMMAND_WRITE_REGISTER               "AT$W="
#define UNA_AT_COMMAND_READ_REGISTER                "AT$R="
#define UNA_AT_COMMAND_END                          "\r"
#define UNA_AT_COMMAND_SEPARATOR                    ","
#define UNA_AT_BUFFER_SIZE_BYTES                    64
#define UNA_AT_SEQUENCE_TIMEOUT_MS                  120000
#if (EMBEDDED_UTILS_AT_MASTER_INSTANCES_NUMBER > 1)
#define AT_MASTER_INSTANCE                          UNA_AT_MASTER_INSTANCE
#endif
#endif
#ifdef UNA_AT_MODE_SLAVE
#define UNA_AT_COMMAND_SEPARATOR                    STRING_CHAR_COMMA
#define UNA_AT_REPLY_DELAY_MS                       5
#if (EMBEDDED_UTILS_AT_SLAVE_INSTANCES_NUMBER > 1)
#define AT_SLAVE_INSTANCE                           UNA_AT_SLAVE_INSTANCE
#endif
#endif

/*** UNA AT local structures ***/

#ifdef UNA_AT_MODE_SLAVE
/*******************************************************************/
typedef struct {
    volatile uint8_t at_process_flag;
    PARSER_context_t* at_parser_ptr;
    UNA_AT_process_cb_t process_callback;
    UNA_AT_write_register_cb_t write_register_callback;
    UNA_AT_read_register_cb_t read_register_callback;
} UNA_AT_context_t;
#endif

/*** UNA_AT local functions declaration ***/

#ifdef UNA_AT_MODE_SLAVE
/*******************************************************************/
static AT_SLAVE_status_t _UNA_AT_write_register_callback(AT_SLAVE_INSTANCE_SINGLE);
static AT_SLAVE_status_t _UNA_AT_read_register_callback(AT_SLAVE_INSTANCE_SINGLE);
#endif

/*** AT local global variables ***/

#ifdef UNA_AT_MODE_SLAVE

static const AT_SLAVE_command_t UNA_AT_COMMANDS_LIST[] = {
    {
        .syntax = "$W=",
        .parameters = "<addr[hex],data[hex]>",
        .description = "Write node register",
        .callback = &_UNA_AT_write_register_callback
    },
    {
        .syntax = "$R=",
        .parameters = "<addr>[hex]",
        .description = "Read node register",
        .callback = &_UNA_AT_read_register_callback
    }
};

static UNA_AT_context_t una_at_ctx;

#endif

/*** AT local functions ***/

#ifdef UNA_AT_MODE_SLAVE
/*******************************************************************/
static void _UNA_AT_at_process_callback(AT_SLAVE_INSTANCE_SINGLE) {
    // Check instance.
    AT_SLAVE_EXIT_INSTANCE(!= UNA_AT_SLAVE_INSTANCE);
    // Set local flag.
    una_at_ctx.at_process_flag = 1;
    // Ask for processing.
    if (una_at_ctx.process_callback != NULL) {
        una_at_ctx.process_callback();
    }
}
#endif

/*******************************************************************/
#ifdef UNA_AT_MODE_MASTER
static UNA_AT_status_t _UNA_AT_append_register(char_t* command, uint32_t reg_value, uint32_t* command_size) {
#endif
#ifdef UNA_AT_MODE_SLAVE
static void _UNA_AT_append_register(uint32_t reg_value) {
#endif
    // Local variables.
#ifdef UNA_AT_MODE_MASTER
    UNA_AT_status_t status = UNA_AT_SUCCESS;
    STRING_status_t string_status = STRING_SUCCESS;
#endif
    uint8_t byte = 0;
    uint8_t idx = 0;
    uint8_t first_non_zero_found = 0;
    // Convert 32-bits value to byte array.
    for (idx = 0; idx < UNA_REGISTER_SIZE_BYTES; idx++) {
        // Compute byte.
        byte = (uint8_t) ((reg_value >> ((UNA_REGISTER_SIZE_BYTES - 1 - idx) << 3)) & 0xFF);
        // Update flag.
        if (byte != 0) {
            first_non_zero_found = 1;
        }
        // Check flag and index.
        if ((first_non_zero_found != 0) || (idx == (UNA_REGISTER_SIZE_BYTES - 1))) {
            // Convert byte.
#ifdef UNA_AT_MODE_MASTER
            string_status = STRING_append_integer(command, UNA_AT_BUFFER_SIZE_BYTES, (int32_t) byte, STRING_FORMAT_HEXADECIMAL, 0, command_size);
            STRING_exit_error(UNA_AT_ERROR_BASE_STRING);
#endif
#ifdef UNA_AT_MODE_SLAVE
            AT_SLAVE_REPLY_ADD_INTEGER((int32_t) byte, STRING_FORMAT_HEXADECIMAL, 0);
#endif
        }
    }
#ifdef UNA_AT_MODE_MASTER
errors:
    return status;
#endif
}

#ifdef UNA_AT_MODE_MASTER
/*******************************************************************/
static UNA_AT_status_t _UNA_AT_send(UNA_access_parameters_t* access_params, char_t* command, AT_MASTER_data_t* data,  UNA_access_status_t* access_status) {
    // Local variables.
    UNA_AT_status_t status = UNA_AT_SUCCESS;
    AT_MASTER_status_t at_master_status = AT_MASTER_SUCCESS;
    AT_MASTER_command_t at_master_command;
    AT_MASTER_reply_status_t at_master_reply_status;
    uint8_t command_buffer[UNA_AT_BUFFER_SIZE_BYTES] = { 0x00 };
    uint8_t command_size = 0;
    // Fill command buffer.
    while (*command) {
        command_buffer[command_size] = (uint8_t) (*(command++));
        command_size++;
    }
    command_buffer[command_size++] = STRING_CHAR_CR;
    command_buffer[command_size++] = STRING_CHAR_NULL;
    // Build command.
    at_master_command.syntax = (char_t*) command_buffer;
    at_master_command.reply_timeout_ms = ((access_params->reply_params).timeout_ms);
    at_master_command.sequence_timeout_ms = UNA_AT_SEQUENCE_TIMEOUT_MS;
    // Send command through UART.
    at_master_status = AT_MASTER_SET_DESTINATION_ADDRESS(access_params->node_addr);
    AT_MASTER_exit_error(UNA_AT_ERROR_BASE_AT_MASTER);
    at_master_status = AT_MASTER_SEND_COMMAND(&at_master_command, data, 1, &at_master_reply_status);
    AT_MASTER_exit_error(UNA_AT_ERROR_BASE_AT_MASTER);
    // Update status.
    if (access_status != NULL) {
        access_status->error_received = at_master_reply_status.error_received;
        access_status->parser_error = at_master_reply_status.parser_error;
        access_status->reply_timeout = at_master_reply_status.reply_timeout;
        access_status->sequence_timeout = at_master_reply_status.sequence_timeout;
    }
errors:
    return status;
}
#endif

#ifdef UNA_AT_MODE_SLAVE
/*******************************************************************/
static AT_SLAVE_status_t _UNA_AT_write_register_callback(AT_SLAVE_INSTANCE_SINGLE) {
    // Local variables.
    AT_SLAVE_status_t status = AT_SLAVE_SUCCESS;
    PARSER_status_t parser_status = PARSER_SUCCESS;
    uint32_t reg_addr = 0;
    uint32_t reg_value = 0;
    uint32_t reg_mask = 0;
    // Check instance.
    AT_SLAVE_CHECK_INSTANCE(!= UNA_AT_SLAVE_INSTANCE);
    // Delay to ensure that the master node has switched to RX.
    status = AT_SLAVE_DELAY_MILLISECONDS(UNA_AT_REPLY_DELAY_MS);
    if (status != AT_SLAVE_SUCCESS) goto errors;
    // Read address parameter.
    parser_status = SWREG_parse_register(una_at_ctx.at_parser_ptr, UNA_AT_COMMAND_SEPARATOR, &reg_addr);
    PARSER_exit_error(AT_SLAVE_ERROR_BASE_PARSER);
    // First try with 3 parameters.
    parser_status = SWREG_parse_register(una_at_ctx.at_parser_ptr, UNA_AT_COMMAND_SEPARATOR, &reg_value);
    if (parser_status == PARSER_SUCCESS) {
        // Try parsing register mask parameter.
        parser_status = SWREG_parse_register(una_at_ctx.at_parser_ptr, STRING_CHAR_NULL, &reg_mask);
        PARSER_exit_error(AT_SLAVE_ERROR_BASE_PARSER);
    }
    else {
        // Try with only 2 parameters.
        parser_status = SWREG_parse_register(una_at_ctx.at_parser_ptr, STRING_CHAR_NULL, &reg_value);
        PARSER_exit_error(AT_SLAVE_ERROR_BASE_PARSER);
        // Perform full write operation since mask is not given.
        reg_mask = UNA_REGISTER_MASK_ALL;
    }
    // Write register.
    if (una_at_ctx.write_register_callback != NULL) {
        // Execute write callback.
        status = una_at_ctx.write_register_callback((uint8_t) reg_addr, reg_value, reg_mask);
        if (status != AT_SLAVE_SUCCESS) goto errors;
    }
    else {
        status = AT_SLAVE_ERROR_COMMAND_EXECUTION;
        goto errors;
    }
errors:
    return status;
}
#endif

#ifdef UNA_AT_MODE_SLAVE
/*******************************************************************/
static AT_SLAVE_status_t _UNA_AT_read_register_callback(AT_SLAVE_INSTANCE_SINGLE) {
    // Local variables.
    AT_SLAVE_status_t status = AT_SLAVE_SUCCESS;
    PARSER_status_t parser_status = PARSER_SUCCESS;
    uint32_t reg_addr = 0;
    uint32_t reg_value = 0;
    // Check instance.
    AT_SLAVE_CHECK_INSTANCE(!= UNA_AT_SLAVE_INSTANCE);
    // Delay to ensure that the master node has switched to RX.
    status = AT_SLAVE_DELAY_MILLISECONDS(UNA_AT_REPLY_DELAY_MS);
    if (status != AT_SLAVE_SUCCESS) goto errors;
    // Read address parameter.
    parser_status = SWREG_parse_register(una_at_ctx.at_parser_ptr, STRING_CHAR_NULL, &reg_addr);
    PARSER_exit_error(AT_SLAVE_ERROR_BASE_PARSER);
    // Read register.
    if (una_at_ctx.read_register_callback != NULL) {
        // Execute read callback.
        status = una_at_ctx.read_register_callback((uint8_t) reg_addr, &reg_value);
        if (status != AT_SLAVE_SUCCESS) goto errors;
    }
    else {
        status = AT_SLAVE_ERROR_COMMAND_EXECUTION;
        goto errors;
    }
    // Send reply.
    _UNA_AT_append_register(reg_value);
    AT_SLAVE_REPLY_SEND();
errors:
    return status;
}
#endif

/*** UNA AT functions ***/

/*******************************************************************/
UNA_AT_status_t UNA_AT_init(UNA_AT_configuration_t* configuration) {
    // Local variables.
    UNA_AT_status_t status = UNA_AT_SUCCESS;
#ifdef UNA_AT_MODE_MASTER
    AT_MASTER_status_t at_master_status = AT_MASTER_SUCCESS;
    AT_MASTER_configuration_t at_master_config;
#endif
#ifdef UNA_AT_MODE_SLAVE
    AT_SLAVE_status_t at_slave_status = AT_SLAVE_SUCCESS;
    AT_SLAVE_configuration_t at_slave_config;
    uint8_t idx = 0;
#endif
    // Check parameter.
    if (configuration == NULL) {
        status = UNA_AT_ERROR_NULL_PARAMETER;
        goto errors;
    }
#ifdef UNA_AT_MODE_SLAVE
    // Init context.
    una_at_ctx.at_process_flag = 0;
    una_at_ctx.process_callback = (configuration->process_callback);
    una_at_ctx.write_register_callback = (configuration->write_register_callback);
    una_at_ctx.read_register_callback = (configuration->read_register_callback);
#endif
    // Init low level interface.
#ifdef UNA_AT_MODE_MASTER
    // Configuration.
    at_master_config.terminal_instance = UNA_AT_TERMINAL_INSTANCE;
#ifndef EMBEDDED_UTILS_AT_MASTER_BAUD_RATE
    at_master_config.terminal_baud_rate = (configuration->baud_rate);
#endif
#ifdef AT_MASTER_DYNAMIC_COMMAND_ENDING
    at_master_config.command_ending_cr_enable = 1;
    at_master_config.command_ending_lf_enable = 0;
#endif
#ifdef AT_MASTER_DYNAMIC_REPLY_TRIGGER
    at_master_config.reply_trigger_cr_enable = 1;
    at_master_config.reply_trigger_lf_enable = 0;
#endif
    // Init AT interface.
    at_master_status = AT_MASTER_INIT(&at_master_config);
    AT_MASTER_exit_error(UNA_AT_ERROR_BASE_AT_MASTER);
#endif
#ifdef UNA_AT_MODE_SLAVE
    // Configuration.
    at_slave_config.terminal_instance = UNA_AT_TERMINAL_INSTANCE;
#ifndef EMBEDDED_UTILS_AT_SLAVE_BAUD_RATE
    at_slave_config.terminal_baud_rate = (configuration->baud_rate);
#endif
#ifdef AT_SLAVE_DYNAMIC_COMMAND_TRIGGER
    at_slave_config.command_trigger_cr_enable = 1;
    at_slave_config.command_trigger_lf_enable = 0;
#endif
#ifdef AT_SLAVE_DYNAMIC_REPLY_ENDING
    at_slave_config.reply_ending_cr_enable = 1;
    at_slave_config.reply_ending_lf_enable = 0;
#endif
    at_slave_config.process_callback = &_UNA_AT_at_process_callback;
    // Init AT interface.
    at_slave_status = AT_SLAVE_INIT(&at_slave_config, &(una_at_ctx.at_parser_ptr));
    AT_SLAVE_exit_error(UNA_AT_ERROR_BASE_AT_SLAVE);
    // Register commands.
    for (idx = 0; idx < (sizeof(UNA_AT_COMMANDS_LIST) / sizeof(AT_SLAVE_command_t)); idx++) {
        at_slave_status = AT_SLAVE_REGISTER_COMMAND(&(UNA_AT_COMMANDS_LIST[idx]));
        AT_SLAVE_exit_error(UNA_AT_ERROR_BASE_AT_SLAVE);
    }
#ifdef UNA_AT_CUSTOM_COMMANDS
    *(configuration->parser_context_ptr) = una_at_ctx.at_parser_ptr;
#endif
#endif
errors:
    return status;
}

/*******************************************************************/
UNA_AT_status_t UNA_AT_de_init(void) {
    // Local variables.
    UNA_AT_status_t status = UNA_AT_SUCCESS;
#ifdef UNA_AT_MODE_MASTER
    AT_MASTER_status_t at_master_status = AT_MASTER_SUCCESS;
#endif
#ifdef UNA_AT_MODE_SLAVE
    AT_SLAVE_status_t at_slave_status = AT_SLAVE_SUCCESS;
    uint8_t idx = 0;
#endif
#ifdef UNA_AT_MODE_MASTER
    // Release AT interface.
    at_master_status = AT_MASTER_DE_INIT();
    AT_MASTER_exit_error(UNA_AT_ERROR_BASE_AT_MASTER);
#endif
#ifdef UNA_AT_MODE_SLAVE
    // Unregister commands.
    for (idx = 0; idx < (sizeof(UNA_AT_COMMANDS_LIST) / sizeof(AT_SLAVE_command_t)); idx++) {
        AT_SLAVE_UNREGISTER_COMMAND(&(UNA_AT_COMMANDS_LIST[idx]));
    }
    // Init AT receiver.
    at_slave_status = AT_SLAVE_DE_INIT();
    AT_SLAVE_exit_error(UNA_AT_ERROR_BASE_AT_SLAVE);
#endif
errors:
    return status;
}

#ifdef UNA_AT_MODE_MASTER
/*******************************************************************/
UNA_AT_status_t UNA_AT_send_command(UNA_command_parameters_t* command_params) {
    // Local variables.
    UNA_AT_status_t status = UNA_AT_SUCCESS;
    UNA_access_parameters_t access_params;
    // Check parameter.
    if (command_params == NULL) {
        status = UNA_AT_ERROR_NULL_PARAMETER;
        goto errors;
    }
    // Build access parameters.
    access_params.node_addr = (command_params->node_addr);
    access_params.reg_addr = 0;
    access_params.reply_params.type = UNA_REPLY_TYPE_NONE;
    access_params.reply_params.timeout_ms = 0;
    // Send command.
    status = _UNA_AT_send(&access_params, (command_params->command), NULL, NULL);
    if (status != UNA_AT_SUCCESS) goto errors;
errors:
    return status;
}
#endif

#ifdef UNA_AT_MODE_MASTER
/*******************************************************************/
UNA_AT_status_t UNA_AT_write_register(UNA_access_parameters_t* write_params, uint32_t reg_value, uint32_t reg_mask, UNA_access_status_t* write_status) {
    // Local variables.
    UNA_AT_status_t status = UNA_AT_SUCCESS;
    STRING_status_t string_status = STRING_SUCCESS;
    char_t command[UNA_AT_BUFFER_SIZE_BYTES] = { 0x00 };
    uint32_t command_size = 0;
    AT_MASTER_data_t at_master_data;
#if (UNA_AT_NODE_ACCESS_RETRY_MAX > 1)
    uint32_t retry_count = 0;
#endif
    // Check parameters.
    if ((write_params == NULL) || (write_status == NULL)) {
        status = UNA_AT_ERROR_NULL_PARAMETER;
        goto errors;
    }
    // Reset access status.
    (write_status->all) = 0;
    (write_status->type) = UNA_ACCESS_TYPE_WRITE;
    // Build AT command.
    string_status = STRING_append_string(command, UNA_AT_BUFFER_SIZE_BYTES, UNA_AT_COMMAND_WRITE_REGISTER, &command_size);
    STRING_exit_error(UNA_AT_ERROR_BASE_STRING);
    string_status = STRING_append_integer(command, UNA_AT_BUFFER_SIZE_BYTES, (int32_t) (write_params->reg_addr), STRING_FORMAT_HEXADECIMAL, 0, &command_size);
    STRING_exit_error(UNA_AT_ERROR_BASE_STRING);
    string_status = STRING_append_string(command, UNA_AT_BUFFER_SIZE_BYTES, UNA_AT_COMMAND_SEPARATOR, &command_size);
    STRING_exit_error(UNA_AT_ERROR_BASE_STRING);
    status = _UNA_AT_append_register(command, reg_value, &command_size);
    if (status != UNA_AT_SUCCESS) goto errors;
    // Add mask if needed.
    if (reg_mask != UNA_REGISTER_MASK_ALL) {
        string_status = STRING_append_string(command, UNA_AT_BUFFER_SIZE_BYTES, UNA_AT_COMMAND_SEPARATOR, &command_size);
        STRING_exit_error(UNA_AT_ERROR_BASE_STRING);
        status = _UNA_AT_append_register(command, reg_mask, &command_size);
        if (status != UNA_AT_SUCCESS) goto errors;
    }
    // Build expected data.
    at_master_data.type = AT_MASTER_DATA_TYPE_OK;
#if (UNA_AT_NODE_ACCESS_RETRY_MAX > 1)
    for (retry_count = 0; retry_count < UNA_AT_NODE_ACCESS_RETRY_MAX; retry_count++) {
#endif
        // Send command.
        status = _UNA_AT_send(write_params, command, (((write_params->reply_params).type == UNA_REPLY_TYPE_NONE) ? NULL : &at_master_data), write_status);
        if (status != UNA_AT_SUCCESS) goto errors;
#if (UNA_AT_NODE_ACCESS_RETRY_MAX > 1)
        // Exit on first success.
        if (write_status->flags == 0) break;
    }
#endif
errors:
    return status;
}
#endif

#ifdef UNA_AT_MODE_MASTER
/*******************************************************************/
UNA_AT_status_t UNA_AT_read_register(UNA_access_parameters_t* read_params, uint32_t* reg_value, UNA_access_status_t* read_status) {
    // Local variables.
    UNA_AT_status_t status = UNA_AT_SUCCESS;
    STRING_status_t string_status = STRING_SUCCESS;
    char_t command[UNA_AT_BUFFER_SIZE_BYTES] = { 0x00 };
    uint32_t command_size = 0;
    AT_MASTER_data_t at_master_data;
    uint8_t reg_bytes[SWREG_REGISTER_SIZE_BYTES];
    uint32_t reg_size_bytes = 0;
    uint8_t idx = 0;
#if (UNA_AT_NODE_ACCESS_RETRY_MAX > 1)
    uint32_t retry_count = 0;
#endif
    // Check parameters.
    if ((read_params == NULL) || (read_status == NULL) || (reg_value == NULL)) {
        status = UNA_AT_ERROR_NULL_PARAMETER;
        goto errors;
    }
    // Reset access status.
    (read_status->all) = 0;
    (read_status->type) = UNA_ACCESS_TYPE_READ;
    // Build AT command.
    string_status = STRING_append_string(command, UNA_AT_BUFFER_SIZE_BYTES, UNA_AT_COMMAND_READ_REGISTER, &command_size);
    STRING_exit_error(UNA_AT_ERROR_BASE_STRING);
    string_status = STRING_append_integer(command, UNA_AT_BUFFER_SIZE_BYTES, (int32_t) (read_params->reg_addr), STRING_FORMAT_HEXADECIMAL, 0, &command_size);
    STRING_exit_error(UNA_AT_ERROR_BASE_STRING);
    // Build expected data.
    at_master_data.type = AT_MASTER_DATA_TYPE_BYTE_ARRAY;
    at_master_data.maximum_size = SWREG_REGISTER_SIZE_BYTES;
    at_master_data.exact_size = 0;
    at_master_data.byte_array = (uint8_t*) reg_bytes;
    at_master_data.extracted_size = &reg_size_bytes;
#if (UNA_AT_NODE_ACCESS_RETRY_MAX > 1)
    for (retry_count = 0; retry_count < UNA_AT_NODE_ACCESS_RETRY_MAX; retry_count++) {
#endif
        // Send command.
        status = _UNA_AT_send(read_params, command, (((read_params->reply_params).type == UNA_REPLY_TYPE_NONE) ? NULL : &at_master_data), read_status);
        if (status != UNA_AT_SUCCESS) goto errors;
#if (UNA_AT_NODE_ACCESS_RETRY_MAX > 1)
        // Exit on first success.
        if (read_status->flags == 0) break;
    }
#endif
    // Convert byte array to 32 bits value.
    (*reg_value) = 0;
    for (idx = 0; idx < reg_size_bytes; idx++) {
        (*reg_value) |= (reg_bytes[idx] << ((reg_size_bytes - 1 - idx) << 3));
    }

errors:
    return status;
}
#endif

#ifdef UNA_AT_MODE_MASTER
/*******************************************************************/
UNA_AT_status_t UNA_AT_scan(UNA_node_t* node_list, uint8_t node_list_size, uint8_t* node_count) {
    // Local variables.
    UNA_AT_status_t status = UNA_AT_SUCCESS;
    UNA_access_parameters_t read_params;
    UNA_access_status_t read_status;
    UNA_node_address_t node_addr = 0;
    uint32_t reg_value = 0;
    // Check parameters.
    if ((node_list == NULL) || (node_count == NULL)) {
        status = UNA_AT_ERROR_NULL_PARAMETER;
        goto errors;
    }
    // Reset count.
    (*node_count) = 0;
    // Build read input common parameters.
    read_params.reg_addr = UNA_AT_SCAN_REGISTER_ADDRESS;
    read_params.reply_params.timeout_ms = UNA_AT_SCAN_REGISTER_TIMEOUT_MS;
    read_params.reply_params.type = UNA_REPLY_TYPE_VALUE;
    // Loop on all addresses.
    for (node_addr = (UNA_NODE_ADDRESS_MASTER + 1); node_addr < UNA_NODE_ADDRESS_R4S8CR_START; node_addr++) {
        // Update address.
        read_params.node_addr = node_addr;
        // Read UNA_AT_ID register.
        status = UNA_AT_read_register(&read_params, &reg_value, &read_status);
        if (status != UNA_AT_SUCCESS) goto errors;
        // Check reply status.
        if (read_status.flags == 0) {
            // Check node address consistency.
            if (SWREG_read_field(reg_value, UNA_AT_SCAN_REGISTER_MASK_NODE_ADDRESS) == node_addr) {
                // Update board ID.
                node_list[(*node_count)].address = SWREG_read_field(reg_value, UNA_AT_SCAN_REGISTER_MASK_NODE_ADDRESS);
                node_list[(*node_count)].board_id = SWREG_read_field(reg_value, UNA_AT_SCAN_REGISTER_MASK_BOARD_ID);
                // Update node count.
                (*node_count)++;
            }
        }
        // Check index.
        if ((*node_count) >= node_list_size) break;
    }
errors:
    return status;
}
#endif

#ifdef UNA_AT_MODE_SLAVE
/*******************************************************************/
UNA_AT_status_t UNA_AT_process(void) {
    // Local variables.
    UNA_AT_status_t status = UNA_AT_SUCCESS;
    AT_SLAVE_status_t at_slave_status = AT_SLAVE_SUCCESS;
    // Check AT flag.
    if (una_at_ctx.at_process_flag != 0) {
        // Clear flag.
        una_at_ctx.at_process_flag = 0;
        // Process AT parser.
        at_slave_status = AT_SLAVE_PROCESS();
        AT_SLAVE_exit_error(UNA_AT_ERROR_BASE_AT_SLAVE);
    }
errors:
    return status;
}
#endif

#if ((defined UNA_AT_MODE_SLAVE) && (defined UNA_AT_CUSTOM_COMMANDS))
/*******************************************************************/
UNA_AT_status_t UNA_AT_register_command(const AT_SLAVE_command_t* command) {
    // Local variables.
    UNA_AT_status_t status = UNA_AT_SUCCESS;
    AT_SLAVE_status_t at_slave_status = AT_SLAVE_SUCCESS;
    // Register command.
    at_slave_status = AT_SLAVE_REGISTER_COMMAND(command);
    AT_SLAVE_exit_error(UNA_AT_ERROR_BASE_AT_SLAVE);
errors:
    return status;
}
#endif

#if ((defined UNA_AT_MODE_SLAVE) && (defined UNA_AT_CUSTOM_COMMANDS))
/*******************************************************************/
UNA_AT_status_t UNA_AT_unregister_command(const AT_SLAVE_command_t* command) {
    // Local variables.
    UNA_AT_status_t status = UNA_AT_SUCCESS;
    AT_SLAVE_status_t at_slave_status = AT_SLAVE_SUCCESS;
    // Unregister command.
    at_slave_status = AT_SLAVE_UNREGISTER_COMMAND(command);
    AT_SLAVE_exit_error(UNA_AT_ERROR_BASE_AT_SLAVE);
errors:
    return status;
}
#endif

#if ((defined UNA_AT_MODE_SLAVE) && (defined UNA_AT_CUSTOM_COMMANDS))
/*******************************************************************/
void UNA_AT_reply_add_string(char_t* str) {
    AT_SLAVE_REPLY_ADD_STRING(str);
}
#endif

#if ((defined UNA_AT_MODE_SLAVE) && (defined UNA_AT_CUSTOM_COMMANDS))
/*******************************************************************/
void UNA_AT_reply_add_integer(int32_t value, STRING_format_t format, uint8_t print_prefix) {
    AT_SLAVE_REPLY_ADD_INTEGER(value, format, print_prefix);
}
#endif

#if ((defined UNA_AT_MODE_SLAVE) && (defined UNA_AT_CUSTOM_COMMANDS))
/*******************************************************************/
void UNA_AT_reply_add_byte_array(uint8_t* data, uint32_t data_size_bytes, uint8_t print_prefix) {
    AT_SLAVE_REPLY_BYTE_ARRAY(data, data_size_bytes, print_prefix);
}
#endif

#if ((defined UNA_AT_MODE_SLAVE) && (defined UNA_AT_CUSTOM_COMMANDS))
/*******************************************************************/
void UNA_AT_reply_send(void) {
    AT_SLAVE_REPLY_SEND();
}
#endif

/*** UNA AT compilation flags check ***/

#if (!(defined UNA_AT_MODE_MASTER) && !(defined UNA_AT_MODE_SLAVE))
#error "una-at: None mode selected"
#endif
#if ((defined UNA_AT_MODE_MASTER) && (defined UNA_AT_MODE_SLAVE))
#error "una-at: Only one mode must be selected"
#endif
#ifdef EMBEDDED_UTILS_AT_MASTER_COMMAND_ENDING_LF_ENABLE
#error "una-at: Protocol requires CR as single command ending"
#endif
#ifdef EMBEDDED_UTILS_AT_MASTER_REPLY_TRIGGER_LF_ENABLE
#error "una-at: Protocol requires CR as single reply trigger"
#endif
#ifdef EMBEDDED_UTILS_AT_SLAVE_COMMAND_TRIGGER_LF_ENABLE
#error "una-at: Protocol requires CR as single command trigger"
#endif
#ifdef EMBEDDED_UTILS_AT_SLAVE_REPLY_ENDING_LF_ENABLE
#error "una-at: Protocol requires CR as single reply ending"
#endif

#endif /* UNA_AT_DISABLE */
