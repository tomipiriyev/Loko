#include "gnss_trace.h"
#include <bsp.h>
#include <utils.h>

/* -------------------------------------------------------------------------- */

#define GTRACE_VBAT_BASE_MV  (3000UL)
#define GTRACE_VBAT_SCALE_MV (10UL)

/* -------------------------------------------------------------------------- */

uint8_t gtrace_get_vbat_offset_mv_div10(uint32_t vbat_mv) {
    if (vbat_mv <= GTRACE_VBAT_BASE_MV) {
        return 0;
    }

    uint32_t offset = (vbat_mv - GTRACE_VBAT_BASE_MV) / GTRACE_VBAT_SCALE_MV;
    if (offset >= UINT8_MAX) {
        return UINT8_MAX;
    }

    return (uint8_t)offset;
}

/* -------------------------------------------------------------------------- */

uint32_t gtrace_get_vbat_mv(uint8_t vbat_offset_mv_div10) {
    return GTRACE_VBAT_BASE_MV + ((uint32_t)vbat_offset_mv_div10 * GTRACE_VBAT_SCALE_MV);
}

/* -------------------------------------------------------------------------- */

static uint8_t _checksum(uint8_t const *data, size_t size) {
    uint8_t checksum = (uint8_t)size;

    for (size_t i = 0; i < size; i++) {
        checksum -= data[i];
    }

    return checksum;
}

/* -------------------------------------------------------------------------- */

static void _add_checksum(gtrace_record_t *record) {
    record->checksum = _checksum((uint8_t *const)record, sizeof(gtrace_record_t) - 1 /* checksum */);
}

/* -------------------------------------------------------------------------- */

static uint8_t _get_checksum(gtrace_record_t *record) {
    return _checksum((uint8_t *const)record, sizeof(gtrace_record_t) - 1 /* checksum */);
}

/* -------------------------------------------------------------------------- */

static size_t _get_next_page(size_t page) {
    size_t next_page = (page + 1) % bsp_flash_get_gnss_trace_page_count();
    return next_page;
}

/* -------------------------------------------------------------------------- */

static bool _is_empty_record(gtrace_record_t const *record) {
    uint8_t const *data = (uint8_t const *)record;
    for (size_t i = 0; i < sizeof(*record); i++) {
        if (data[i] != UINT8_MAX) {
            return false;
        }
    }
    return true;
}

/* -------------------------------------------------------------------------- */

static void _switch_page(gtrace_t *context) {
    context->current_page = _get_next_page(context->current_page);
    bsp_flash_gnss_trace_erase(context->current_page);

    context->current_index = 0;
    if (context->written_records >= context->max_records) {
        context->written_records -= context->rec_per_page;
    }
}

/* -------------------------------------------------------------------------- */

static size_t _check_page(gtrace_t const *context, size_t page) {
    size_t page_offset = bsp_flash_get_gnss_trace_page_size() * page;

    size_t empty_records = 0;
    size_t invalid_record = 0;

    for (size_t i = 0; i < context->rec_per_page; i++) {
        gtrace_record_t record;
        size_t record_offset = (i * sizeof(gtrace_record_t)) + page_offset;
        bsp_flash_gnss_trace_read(record_offset, &record, sizeof(gtrace_record_t));

        if (_is_empty_record(&record) == true) {
            empty_records++;
        } else {
            if (record.checksum != _get_checksum(&record)) {
                invalid_record++;
            }
        }
    }

    if (invalid_record > 0) {
        LOG_WARNING("Erase page %u, Empty records %u, Invalid records %d", page, empty_records, invalid_record);
        bsp_flash_gnss_trace_erase(page);
        return 0;
    }

    return context->rec_per_page - empty_records;
}

/* -------------------------------------------------------------------------- */

gtrace_result_t gtrace_init(gtrace_t *context) {
    size_t page_count = bsp_flash_get_gnss_trace_page_count();

    context->rec_per_page = bsp_flash_get_gnss_trace_page_size() / sizeof(gtrace_record_t);
    context->max_records = context->rec_per_page * bsp_flash_get_gnss_trace_page_count();
    context->written_records = 0;
    context->current_page = page_count - 1;
    context->current_index = context->rec_per_page;

    bool is_full_filled_page_found = false;
    for (size_t i = 0; i < page_count; i++) {
        size_t rec_count = _check_page(context, i);

        if (is_full_filled_page_found == false) {
            if (rec_count < context->rec_per_page) {
                is_full_filled_page_found = true;
                context->current_page = i;
                context->current_index = rec_count;
            }
        }

        context->written_records += rec_count;
    }

    return GTRACE_RESULT_OK;
}

/* -------------------------------------------------------------------------- */

gtrace_result_t gtrace_add(gtrace_t *context, gtrace_record_t *record) {
    if (context->current_index >= context->rec_per_page) {
        _switch_page(context);
    }

    _add_checksum(record);

    size_t page_offset = bsp_flash_get_gnss_trace_page_size() * context->current_page;
    size_t record_offset = (context->current_index * sizeof(gtrace_record_t)) + page_offset;
    bsp_flash_gnss_trace_write(record_offset, record, sizeof(gtrace_record_t));
    context->current_index++;
    context->written_records++;

    return GTRACE_RESULT_OK;
}

/* -------------------------------------------------------------------------- */

size_t gtrace_get_record_count(gtrace_t const *context) {
    return context->written_records;
}

/* -------------------------------------------------------------------------- */

gtrace_result_t gtrace_get_record(gtrace_t const *context, size_t index, gtrace_record_t *record) {
    if (index >= context->written_records) {
        return GTRACE_RESULT_ERROR;
    }

    size_t rec_per_page = context->rec_per_page;
    size_t page_count = context->max_records / rec_per_page;

    /*
     * If data was written linearly from page 0, the write cursor absolute
     * position equals written_records. After the first wrap/page-drop this
     * relation is broken and the oldest record starts from next page.
     */
    bool is_linear_layout =
        (context->written_records == ((context->current_page * rec_per_page) + context->current_index));

    size_t first_record_index = 0;
    if (is_linear_layout == false) {
        first_record_index = ((context->current_page + 1) % page_count) * rec_per_page;
    }

    size_t real_index = (first_record_index + index) % context->max_records;
    size_t page = real_index / rec_per_page;
    size_t idx_in_page = real_index % rec_per_page;

    size_t page_offset = bsp_flash_get_gnss_trace_page_size() * page;
    size_t record_offset = (idx_in_page * sizeof(gtrace_record_t)) + page_offset;
    bsp_flash_gnss_trace_read(record_offset, record, sizeof(gtrace_record_t));

    return (record->checksum == _get_checksum(record)) ? GTRACE_RESULT_OK : GTRACE_RESULT_ERROR;
}

/* -------------------------------------------------------------------------- */

void gtrace_erase_all(gtrace_t *context) {
    const size_t PAGE_COUNT = bsp_flash_get_gnss_trace_page_count();
    for (size_t i = 0; i < PAGE_COUNT; i++) {
        bsp_flash_gnss_trace_erase(i);
    }

    context->current_index = 0;
    context->current_page = 0;
    context->written_records = 0;
}

/* -------------------------------------------------------------------------- */
