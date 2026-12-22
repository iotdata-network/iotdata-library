/*
 * IoT Sensor Telemetry Protocol
 * Copyright(C) 2026 Matthew Gream (https://libiotdata.org)
 *
 * test_complete.c - comprehensive test suite for all field types
 *
 * Defines two custom variants to exercise every field type:
 *   Variant 0: "complete" — all bundled field types plus AQ PM/Gas,
 *              depth, and image (3 presence bytes, 16 fields)
 *   Variant 1: "standalone" — all standalone sub-field types
 *              (3 presence bytes, 15 fields)
 *
 * Tests: field round-trips, boundary values, error conditions,
 * peek, TLV typed helpers, JSON round-trip with TLV, decode
 * error paths, encode buffer overflow, and image compression.
 */

#include "test_common.h"

/* ---------------------------------------------------------------------------
 * Custom variant definitions
 * -------------------------------------------------------------------------*/

const iotdata_variant_def_t complete_variants[2] = {
    /* Variant 0: complete — bundled fields + extras not in default */
    [0] = {
        .name = "complete",
        .num_pres_bytes = 3,
        .fields = {
            /* pres0 (6 fields) */
            { IOTDATA_FIELD_BATTERY,           "battery" },
            { IOTDATA_FIELD_LINK,              "link" },
            { IOTDATA_FIELD_ENVIRONMENT,       "environment" },
            { IOTDATA_FIELD_WIND,              "wind" },
            { IOTDATA_FIELD_RAIN,              "rain" },
            { IOTDATA_FIELD_SOLAR,             "solar" },
            /* pres1 (7 fields) */
            { IOTDATA_FIELD_CLOUDS,            "clouds" },
            { IOTDATA_FIELD_AIR_QUALITY_INDEX, "air_quality" },
            { IOTDATA_FIELD_AIR_QUALITY_PM,    "air_quality_pm" },
            { IOTDATA_FIELD_AIR_QUALITY_GAS,   "air_quality_gas" },
            { IOTDATA_FIELD_RADIATION,         "radiation" },
            { IOTDATA_FIELD_DEPTH,             "depth" },
            { IOTDATA_FIELD_POSITION,          "position" },
            /* pres2 (7 fields) */
            { IOTDATA_FIELD_DATETIME,          "datetime" },
            { IOTDATA_FIELD_IMAGE,             "image" },
            { IOTDATA_FIELD_FLAGS,             "flags" },
            { IOTDATA_FIELD_NONE,              NULL },
            { IOTDATA_FIELD_NONE,              NULL },
            { IOTDATA_FIELD_NONE,              NULL },
            { IOTDATA_FIELD_NONE,              NULL },
        },
    },
    /* Variant 1: standalone — individual sub-field types */
    [1] = {
        .name = "standalone",
        .num_pres_bytes = 3,
        .fields = {
            /* pres0 (6 fields) */
            { IOTDATA_FIELD_BATTERY,           "battery" },
            { IOTDATA_FIELD_TEMPERATURE,       "temperature" },
            { IOTDATA_FIELD_PRESSURE,          "pressure" },
            { IOTDATA_FIELD_HUMIDITY,          "humidity" },
            { IOTDATA_FIELD_WIND_SPEED,        "wind_speed" },
            { IOTDATA_FIELD_WIND_DIRECTION,    "wind_direction" },
            /* pres1 (7 fields) */
            { IOTDATA_FIELD_WIND_GUST,         "wind_gust" },
            { IOTDATA_FIELD_RAIN_RATE,         "rain_rate" },
            { IOTDATA_FIELD_RAIN_SIZE,         "rain_size" },
            { IOTDATA_FIELD_RADIATION_CPM,     "radiation_cpm" },
            { IOTDATA_FIELD_RADIATION_DOSE,    "radiation_dose" },
            { IOTDATA_FIELD_DEPTH,             "depth" },
            { IOTDATA_FIELD_POSITION,          "position" },
            /* pres2 (7 fields) */
            { IOTDATA_FIELD_DATETIME,          "datetime" },
            { IOTDATA_FIELD_FLAGS,             "flags" },
            { IOTDATA_FIELD_NONE,              NULL },
            { IOTDATA_FIELD_NONE,              NULL },
            { IOTDATA_FIELD_NONE,              NULL },
            { IOTDATA_FIELD_NONE,              NULL },
            { IOTDATA_FIELD_NONE,              NULL },
        },
    },
};

/* =========================================================================
 * Section 1: Field round-trips for types not in the default variant
 * =========================================================================*/

static void test_aq_pm_round_trip(void) {
    TEST("Air quality PM round-trip");
    begin(0, 1, 1);

    uint16_t pm[4] = { 100, 250, 75, 500 };
    ASSERT_OK(iotdata_encode_air_quality_pm(&enc, 0x0F, pm), "encode");
    finish();
    decode_pkt();

    ASSERT_EQ(!!IOTDATA_FIELD_PRESENT(dec.fields, IOTDATA_FIELD_AIR_QUALITY_PM), 1, "present");
    {
        uint8_t pm_present;
        uint16_t pm_out[IOTDATA_AIR_QUALITY_PM_COUNT];
        rewind_dec();
        ASSERT_OK(iotdata_decode_air_quality_pm(&dec, &pm_present, pm_out), "decode air_quality_pm");
        ASSERT_EQ_U(pm_present, 0x0F, "mask");
        ASSERT_EQ_U(pm_out[0], 100, "pm1.0");
        ASSERT_EQ_U(pm_out[1], 250, "pm2.5");
        ASSERT_EQ_U(pm_out[2], 75, "pm4.0");
        ASSERT_EQ_U(pm_out[3], 500, "pm10");
    }
    PASS();
}

static void test_aq_pm_partial(void) {
    TEST("Air quality PM partial (2 channels)");
    begin(0, 1, 2);

    uint16_t pm[4] = { 50, 0, 0, 200 };
    ASSERT_OK(iotdata_encode_air_quality_pm(&enc, 0x09, pm), "encode"); /* PM1.0 + PM10 */
    finish();
    decode_pkt();

    {
        uint8_t pm_present;
        uint16_t pm_out[IOTDATA_AIR_QUALITY_PM_COUNT];
        rewind_dec();
        ASSERT_OK(iotdata_decode_air_quality_pm(&dec, &pm_present, pm_out), "decode air_quality_pm");
        ASSERT_EQ_U(pm_present, 0x09, "mask");
        ASSERT_EQ_U(pm_out[0], 50, "pm1.0");
        ASSERT_EQ_U(pm_out[3], 200, "pm10");
    }
    PASS();
}

static void test_aq_gas_round_trip(void) {
    TEST("Air quality gas round-trip");
    begin(0, 1, 3);

    uint16_t gas[8] = { 200, 100, 5000, 500, 250, 100, 0, 0 };
    ASSERT_OK(iotdata_encode_air_quality_gas(&enc, 0x3F, gas), "encode"); /* first 6 slots */
    finish();
    decode_pkt();

    ASSERT_EQ(!!IOTDATA_FIELD_PRESENT(dec.fields, IOTDATA_FIELD_AIR_QUALITY_GAS), 1, "present");
    {
        uint8_t gas_present;
        uint16_t gas_out[IOTDATA_AIR_QUALITY_GAS_COUNT];
        rewind_dec();
        ASSERT_OK(iotdata_decode_air_quality_gas(&dec, &gas_present, gas_out), "decode air_quality_gas");
        ASSERT_EQ_U(gas_present, 0x3F, "mask");
        ASSERT_EQ_U(gas_out[0], 200, "voc");
        ASSERT_EQ_U(gas_out[1], 100, "nox");
        ASSERT_EQ_U(gas_out[2], 5000, "co2");
        ASSERT_EQ_U(gas_out[3], 500, "co");
        ASSERT_EQ_U(gas_out[4], 250, "hcho");
        ASSERT_EQ_U(gas_out[5], 100, "o3");
    }
    PASS();
}

static void test_depth_round_trip(void) {
    TEST("Depth round-trip");
    begin(0, 1, 4);

    ASSERT_OK(iotdata_encode_depth(&enc, 500), "encode");
    finish();
    decode_pkt();

    ASSERT_EQ(!!IOTDATA_FIELD_PRESENT(dec.fields, IOTDATA_FIELD_DEPTH), 1, "present");
    {
        uint16_t depth_cm;
        rewind_dec();
        ASSERT_OK(iotdata_decode_depth(&dec, &depth_cm), "decode depth");
        ASSERT_EQ_U(depth_cm, 500, "depth");
    }
    PASS();
}

static void test_image_round_trip(void) {
    TEST("Image round-trip");
    begin(0, 1, 5);

    uint8_t img[] = { 0xFF, 0x00, 0xAA, 0x55 };
    ASSERT_OK(iotdata_encode_image(&enc, IOTDATA_IMAGE_FMT_BILEVEL, IOTDATA_IMAGE_SIZE_24x18, IOTDATA_IMAGE_COMP_RAW, IOTDATA_IMAGE_FLAG_INVERT, img, 4), "encode");
    finish();
    decode_pkt();

    ASSERT_EQ(!!IOTDATA_FIELD_PRESENT(dec.fields, IOTDATA_FIELD_IMAGE), 1, "present");
    {
        iotdata_field_image_scratch_t img_scratch;
        uint8_t pixel_format;
        uint8_t size_tier;
        uint8_t compression;
        uint8_t flags;
        const uint8_t *data;
        uint8_t data_len;
        rewind_dec();
        ASSERT_OK(iotdata_decode_image(&dec, &pixel_format, &size_tier, &compression, &flags, &data, &data_len, &img_scratch), "decode image");
        ASSERT_EQ(pixel_format, IOTDATA_IMAGE_FMT_BILEVEL, "fmt");
        ASSERT_EQ(size_tier, IOTDATA_IMAGE_SIZE_24x18, "size");
        ASSERT_EQ(compression, IOTDATA_IMAGE_COMP_RAW, "comp");
        ASSERT_EQ(flags & IOTDATA_IMAGE_FLAG_INVERT, IOTDATA_IMAGE_FLAG_INVERT, "invert");
        ASSERT_EQ(data_len, 4, "len");
        ASSERT_EQ(data[0], 0xFF, "px0");
        ASSERT_EQ(data[1], 0x00, "px1");
        ASSERT_EQ(data[2], 0xAA, "px2");
        ASSERT_EQ(data[3], 0x55, "px3");
    }
    PASS();
}

/* =========================================================================
 * Section 2: Full variant tests
 * =========================================================================*/

static void test_complete_variant_all_fields(void) {
    TEST("Complete variant - all 16 fields");
    begin(0, 100, 500);

    ASSERT_OK(iotdata_encode_battery(&enc, 90, true), "bat");
    ASSERT_OK(iotdata_encode_link(&enc, -80, 0.0f), "link");
    ASSERT_OK(iotdata_encode_environment(&enc, 20.0f, 1013, 50), "env");
    ASSERT_OK(iotdata_encode_wind(&enc, 8.0f, 225, 12.0f), "wind");
    ASSERT_OK(iotdata_encode_rain(&enc, 5, 20), "rain");
    ASSERT_OK(iotdata_encode_solar(&enc, 300, 5), "solar");
    ASSERT_OK(iotdata_encode_clouds(&enc, 4), "cloud");
    ASSERT_OK(iotdata_encode_air_quality_index(&enc, 75), "aqi");
    uint16_t pm[4] = { 50, 120, 80, 200 };
    ASSERT_OK(iotdata_encode_air_quality_pm(&enc, 0x0F, pm), "aq_pm");
    uint16_t gas[8] = { 200, 100, 5000, 500, 250, 100, 0, 0 };
    ASSERT_OK(iotdata_encode_air_quality_gas(&enc, 0x3F, gas), "aq_gas");
    ASSERT_OK(iotdata_encode_radiation(&enc, 100, 0.50f), "rad");
    ASSERT_OK(iotdata_encode_depth(&enc, 250), "depth");
    ASSERT_OK(iotdata_encode_position(&enc, 51.5, -0.1), "pos");
    ASSERT_OK(iotdata_encode_datetime(&enc, 86400), "dt");
    uint8_t img[] = { 0xDE, 0xAD };
    ASSERT_OK(iotdata_encode_image(&enc, 0, 0, 0, 0, img, 2), "img");
    ASSERT_OK(iotdata_encode_flags(&enc, 0x42), "flags");
    finish();
    decode_pkt();

    /* Spot-check a selection of fields (90% round-trips exactly with 5-bit quantisation) */
    {
        uint8_t level_percent;
        rewind_dec();
        ASSERT_OK(iotdata_decode_battery(&dec, &level_percent, NULL), "decode battery");
        ASSERT_EQ(level_percent, 90, "bat");
    }
    {
        uint8_t pm_present;
        uint16_t pm_out[IOTDATA_AIR_QUALITY_PM_COUNT];
        rewind_dec();
        ASSERT_OK(iotdata_decode_air_quality_pm(&dec, &pm_present, pm_out), "decode air_quality_pm");
        ASSERT_EQ_U(pm_present, 0x0F, "pm_mask");
        ASSERT_EQ_U(pm_out[1], 120, "pm25");
    }
    {
        uint8_t gas_present;
        uint16_t gas_out[IOTDATA_AIR_QUALITY_GAS_COUNT];
        rewind_dec();
        ASSERT_OK(iotdata_decode_air_quality_gas(&dec, &gas_present, gas_out), "decode air_quality_gas");
        ASSERT_EQ_U(gas_present, 0x3F, "gas_mask");
        ASSERT_EQ_U(gas_out[2], 5000, "co2");
    }
    {
        uint16_t depth_cm;
        rewind_dec();
        ASSERT_OK(iotdata_decode_depth(&dec, &depth_cm), "decode depth");
        ASSERT_EQ_U(depth_cm, 250, "depth");
    }
    {
        iotdata_field_image_scratch_t img_scratch;
        const uint8_t *data;
        uint8_t data_len;
        rewind_dec();
        ASSERT_OK(iotdata_decode_image(&dec, NULL, NULL, NULL, NULL, &data, &data_len, &img_scratch), "decode image");
        ASSERT_EQ(data_len, 2, "img_len");
        ASSERT_EQ(data[0], 0xDE, "img0");
    }
    {
        uint8_t flags;
        rewind_dec();
        ASSERT_OK(iotdata_decode_flags(&dec, &flags), "decode flags");
        ASSERT_EQ(flags, 0x42, "flags");
    }
    PASS();
}

static void test_standalone_variant_all_fields(void) {
    TEST("Standalone variant - all 15 fields");
    begin(1, 200, 600);

    ASSERT_OK(iotdata_encode_battery(&enc, 60, false), "bat");
    ASSERT_OK(iotdata_encode_temperature(&enc, 22.5f), "temp");
    ASSERT_OK(iotdata_encode_pressure(&enc, 1013), "pres");
    ASSERT_OK(iotdata_encode_humidity(&enc, 55), "hum");
    ASSERT_OK(iotdata_encode_wind_speed(&enc, 5.0f), "wspd");
    ASSERT_OK(iotdata_encode_wind_direction(&enc, 180), "wdir");
    ASSERT_OK(iotdata_encode_wind_gust(&enc, 8.0f), "wgust");
    ASSERT_OK(iotdata_encode_rain_rate(&enc, 10), "rrate");
    ASSERT_OK(iotdata_encode_rain_size(&enc, 20), "rsize");
    ASSERT_OK(iotdata_encode_radiation_cpm(&enc, 1500), "cpm");
    ASSERT_OK(iotdata_encode_radiation_dose(&enc, 0.75f), "dose");
    ASSERT_OK(iotdata_encode_depth(&enc, 100), "depth");
    ASSERT_OK(iotdata_encode_position(&enc, -33.8688, 151.2093), "pos");
    ASSERT_OK(iotdata_encode_datetime(&enc, 43200), "dt");
    ASSERT_OK(iotdata_encode_flags(&enc, 0xFF), "flags");
    finish();
    decode_pkt();

    /* Spot-check standalone fields */
    {
        iotdata_float_t temperature_c;
        rewind_dec();
        ASSERT_OK(iotdata_decode_temperature(&dec, &temperature_c), "decode temperature");
        ASSERT_NEAR(temperature_c, 22.5, 0.25, "temp");
    }
    {
        uint16_t pressure_hpa;
        rewind_dec();
        ASSERT_OK(iotdata_decode_pressure(&dec, &pressure_hpa), "decode pressure");
        ASSERT_EQ(pressure_hpa, 1013, "pres");
    }
    {
        uint8_t humidity_pct;
        rewind_dec();
        ASSERT_OK(iotdata_decode_humidity(&dec, &humidity_pct), "decode humidity");
        ASSERT_EQ(humidity_pct, 55, "hum");
    }
    {
        iotdata_float_t speed_ms;
        rewind_dec();
        ASSERT_OK(iotdata_decode_wind_speed(&dec, &speed_ms), "decode wind_speed");
        ASSERT_NEAR(speed_ms, 5.0, 0.5, "wspd");
    }
    {
        uint16_t direction_deg;
        rewind_dec();
        ASSERT_OK(iotdata_decode_wind_direction(&dec, &direction_deg), "decode wind_direction");
        ASSERT_NEAR(direction_deg, 180, 2.0, "wdir");
    }
    {
        iotdata_float_t gust_ms;
        rewind_dec();
        ASSERT_OK(iotdata_decode_wind_gust(&dec, &gust_ms), "decode wind_gust");
        ASSERT_NEAR(gust_ms, 8.0, 0.5, "wgust");
    }
    {
        uint8_t rate_mmhr;
        rewind_dec();
        ASSERT_OK(iotdata_decode_rain_rate(&dec, &rate_mmhr), "decode rain_rate");
        ASSERT_EQ(rate_mmhr, 10, "rrate");
    }
    {
        uint16_t cpm;
        rewind_dec();
        ASSERT_OK(iotdata_decode_radiation_cpm(&dec, &cpm), "decode radiation_cpm");
        ASSERT_EQ_U(cpm, 1500, "cpm");
    }
    {
        iotdata_float_t usvh;
        rewind_dec();
        ASSERT_OK(iotdata_decode_radiation_dose(&dec, &usvh), "decode radiation_dose");
        ASSERT_NEAR(usvh, 0.75, 0.01, "dose");
    }
    {
        uint16_t depth_cm;
        rewind_dec();
        ASSERT_OK(iotdata_decode_depth(&dec, &depth_cm), "decode depth");
        ASSERT_EQ_U(depth_cm, 100, "depth");
    }
    {
        iotdata_double_t latitude;
        iotdata_double_t longitude;
        rewind_dec();
        ASSERT_OK(iotdata_decode_position(&dec, &latitude, &longitude), "decode position");
        ASSERT_NEAR(latitude, -33.8688, 0.001, "lat");
        ASSERT_NEAR(longitude, 151.2093, 0.001, "lon");
    }
    {
        uint8_t flags;
        rewind_dec();
        ASSERT_OK(iotdata_decode_flags(&dec, &flags), "decode flags");
        ASSERT_EQ(flags, 0xFF, "flags");
    }
    PASS();
}

/* A packet is packed_bits long and the spare bits of its last byte mean NOTHING -- no reader may
   look at them. This guards the hygiene in iotdata_encode_end(), not a promise to a reader: the
   same content goes into two buffers of opposite prior contents, and the bits past the end come
   out zero either way rather than carrying the buffer's history onto the air. */
static void test_encode_clears_unused_tail_bits(void) {
    TEST("Unused tail bits are cleared, not carried over");

    uint8_t a[64], b[64];
    size_t a_len = 0, b_len = 0, bits = 0;
    memset(a, 0x00, sizeof(a));
    memset(b, 0xFF, sizeof(b));

    for (int pass = 0; pass < 2; pass++) {
        iotdata_encoder_t e;
        uint8_t *const buf = (pass == 0) ? a : b;
        ASSERT_OK(iotdata_encode_begin(&e, buf, 64, 1, 20, 400), "begin");
        ASSERT_OK(iotdata_encode_battery(&e, 90, true), "bat");
        ASSERT_OK(iotdata_encode_temperature(&e, -10.0f), "temp");
        ASSERT_OK(iotdata_encode_flags(&e, 0xAA), "flags");
        ASSERT_OK(iotdata_encode_end(&e, (pass == 0) ? &a_len : &b_len), "end");
        bits = e.packed_bits;
    }

    ASSERT_EQ(a_len, b_len, "len match");
    ASSERT_TRUE((bits & 7) != 0, "this packet does not end on a byte boundary");
    const uint8_t pad = (uint8_t)((1U << (8 - (bits & 7))) - 1);
    ASSERT_EQ(a[a_len - 1] & pad, 0, "nothing past the end in a zeroed buffer");
    ASSERT_EQ(b[b_len - 1] & pad, 0, "nor in one that was all ones");
    PASS();
}

/* =========================================================================
 * Section 3: Boundary values
 * =========================================================================*/

static void test_aq_pm_boundaries(void) {
    TEST("AQ PM boundary values (min/max)");
    begin(0, 1, 10);

    /* Min: all zeros */
    uint16_t pm_min[4] = { 0, 0, 0, 0 };
    ASSERT_OK(iotdata_encode_air_quality_pm(&enc, 0x0F, pm_min), "min");
    finish();
    decode_pkt();
    {
        uint16_t pm_out[IOTDATA_AIR_QUALITY_PM_COUNT];
        rewind_dec();
        ASSERT_OK(iotdata_decode_air_quality_pm(&dec, NULL, pm_out), "decode air_quality_pm");
        ASSERT_EQ_U(pm_out[0], 0, "min0");
        ASSERT_EQ_U(pm_out[3], 0, "min3");
    }

    /* Max: 1275 on all channels */
    begin(0, 1, 11);
    uint16_t pm_max[4] = { 1275, 1275, 1275, 1275 };
    ASSERT_OK(iotdata_encode_air_quality_pm(&enc, 0x0F, pm_max), "max");
    finish();
    decode_pkt();
    {
        uint16_t pm_out[IOTDATA_AIR_QUALITY_PM_COUNT];
        rewind_dec();
        ASSERT_OK(iotdata_decode_air_quality_pm(&dec, NULL, pm_out), "decode air_quality_pm");
        ASSERT_EQ_U(pm_out[0], 1275, "max0");
        ASSERT_EQ_U(pm_out[3], 1275, "max3");
    }
    PASS();
}

static void test_aq_gas_boundaries(void) {
    TEST("AQ gas boundary values (max per slot)");
    begin(0, 1, 12);

    uint16_t gas[8] = { 510, 510, 51150, 1023, 5115, 1023, 1023, 1023 };
    ASSERT_OK(iotdata_encode_air_quality_gas(&enc, 0xFF, gas), "max all");
    finish();
    decode_pkt();

    {
        uint16_t gas_out[IOTDATA_AIR_QUALITY_GAS_COUNT];
        rewind_dec();
        ASSERT_OK(iotdata_decode_air_quality_gas(&dec, NULL, gas_out), "decode air_quality_gas");
        ASSERT_EQ_U(gas_out[0], 510, "voc");
        ASSERT_EQ_U(gas_out[1], 510, "nox");
        ASSERT_EQ_U(gas_out[2], 51150, "co2");
        ASSERT_EQ_U(gas_out[3], 1023, "co");
        ASSERT_EQ_U(gas_out[4], 5115, "hcho");
        ASSERT_EQ_U(gas_out[5], 1023, "o3");
        ASSERT_EQ_U(gas_out[6], 1023, "rsvd6");
        ASSERT_EQ_U(gas_out[7], 1023, "rsvd7");
    }
    PASS();
}

static void test_depth_boundaries(void) {
    TEST("Depth boundary values");
    begin(0, 1, 13);
    ASSERT_OK(iotdata_encode_depth(&enc, 0), "min");
    finish();
    decode_pkt();
    {
        uint16_t depth_cm;
        rewind_dec();
        ASSERT_OK(iotdata_decode_depth(&dec, &depth_cm), "decode depth");
        ASSERT_EQ_U(depth_cm, 0, "min");
    }

    begin(0, 1, 14);
    ASSERT_OK(iotdata_encode_depth(&enc, 1023), "max");
    finish();
    decode_pkt();
    {
        uint16_t depth_cm;
        rewind_dec();
        ASSERT_OK(iotdata_decode_depth(&dec, &depth_cm), "decode depth");
        ASSERT_EQ_U(depth_cm, 1023, "max");
    }
    PASS();
}

static void test_image_flags_combinations(void) {
    TEST("Image flag combinations");
    uint8_t px[] = { 0x42 };

    /* Fragment + invert */
    begin(0, 1, 15);
    ASSERT_OK(iotdata_encode_image(&enc, 0, 0, 0, IOTDATA_IMAGE_FLAG_FRAGMENT | IOTDATA_IMAGE_FLAG_INVERT, px, 1), "encode");
    finish();
    decode_pkt();
    {
        iotdata_field_image_scratch_t img_scratch;
        uint8_t flags;
        rewind_dec();
        ASSERT_OK(iotdata_decode_image(&dec, NULL, NULL, NULL, &flags, NULL, NULL, &img_scratch), "decode image");
        ASSERT_EQ(flags & IOTDATA_IMAGE_FLAG_FRAGMENT, IOTDATA_IMAGE_FLAG_FRAGMENT, "fragment");
        ASSERT_EQ(flags & IOTDATA_IMAGE_FLAG_INVERT, IOTDATA_IMAGE_FLAG_INVERT, "invert");
    }

    /* All formats and sizes */
    begin(0, 1, 16);
    ASSERT_OK(iotdata_encode_image(&enc, IOTDATA_IMAGE_FMT_GREY16, IOTDATA_IMAGE_SIZE_64x48, IOTDATA_IMAGE_COMP_HEATSHRINK, 0, px, 1), "grey16+64x48+hs");
    finish();
    decode_pkt();
    {
        iotdata_field_image_scratch_t img_scratch;
        uint8_t pixel_format;
        uint8_t size_tier;
        uint8_t compression;
        rewind_dec();
        ASSERT_OK(iotdata_decode_image(&dec, &pixel_format, &size_tier, &compression, NULL, NULL, NULL, &img_scratch), "decode image");
        ASSERT_EQ(pixel_format, IOTDATA_IMAGE_FMT_GREY16, "fmt");
        ASSERT_EQ(size_tier, IOTDATA_IMAGE_SIZE_64x48, "sz");
        ASSERT_EQ(compression, IOTDATA_IMAGE_COMP_HEATSHRINK, "comp");
    }
    PASS();
}

/* =========================================================================
 * Section 4: Error conditions
 * =========================================================================*/

static void test_aq_pm_errors(void) {
    TEST("AQ PM error conditions");
    begin(0, 1, 20);

    uint16_t pm_high[4] = { 1280, 0, 0, 0 };
    ASSERT_ERR(iotdata_encode_air_quality_pm(&enc, 0x01, pm_high), IOTDATA_ERR_AIR_QUALITY_PM_VALUE_HIGH, "pm too high");
    PASS();
}

static void test_aq_gas_errors(void) {
    TEST("AQ gas error conditions");
    begin(0, 1, 21);

    uint16_t gas_high[8] = { 512, 0, 0, 0, 0, 0, 0, 0 }; /* VOC max 510 */
    ASSERT_ERR(iotdata_encode_air_quality_gas(&enc, 0x01, gas_high), IOTDATA_ERR_AIR_QUALITY_GAS_VALUE_HIGH, "gas too high");
    PASS();
}

static void test_image_errors(void) {
    TEST("Image error conditions");
    begin(0, 1, 22);
    uint8_t px[] = { 0x42 };

    ASSERT_ERR(iotdata_encode_image(&enc, 3, 0, 0, 0, px, 1), IOTDATA_ERR_IMAGE_FORMAT_HIGH, "fmt high");
    ASSERT_ERR(iotdata_encode_image(&enc, 0, 4, 0, 0, px, 1), IOTDATA_ERR_IMAGE_SIZE_HIGH, "sz high");
    ASSERT_ERR(iotdata_encode_image(&enc, 0, 0, 3, 0, px, 1), IOTDATA_ERR_IMAGE_COMPRESSION_HIGH, "comp high");
    ASSERT_ERR(iotdata_encode_image(&enc, 0, 0, 0, 0, NULL, 1), IOTDATA_ERR_IMAGE_DATA_NULL, "data null");
    ASSERT_ERR(iotdata_encode_image(&enc, 0, 0, 0, 0, px, 255), IOTDATA_ERR_IMAGE_DATA_HIGH, "data high");
    PASS();
}

static void test_tlv_errors(void) {
    TEST("TLV error conditions");
    begin(0, 1, 23);

    /* Type too high */
    uint8_t raw[] = { 0x01 };
    ASSERT_ERR(iotdata_encode_tlv(&enc, 64, raw, 1), IOTDATA_ERR_TLV_TYPE_HIGH, "type high");

    /* Data null */
    ASSERT_ERR(iotdata_encode_tlv(&enc, 1, NULL, 1), IOTDATA_ERR_TLV_DATA_NULL, "data null");

    /* String null */
    ASSERT_ERR(iotdata_encode_tlv_string(&enc, 1, NULL), IOTDATA_ERR_TLV_STR_NULL, "str null");

    /* Invalid 6-bit char */
    ASSERT_ERR(iotdata_encode_tlv_string(&enc, 1, "hello[world"), IOTDATA_ERR_TLV_STR_CHAR_INVALID, "str char invalid");

    /* TLV full (overflow IOTDATA_TLV_MAX) */
    for (int i = 0; i < IOTDATA_TLV_MAX; i++)
        ASSERT_OK(iotdata_encode_tlv(&enc, 0x20, raw, 1), "fill");
    ASSERT_ERR(iotdata_encode_tlv(&enc, 0x20, raw, 1), IOTDATA_ERR_TLV_FULL, "full");

    PASS();
}

static void test_encode_buffer_overflow(void) {
    TEST("Encode buffer overflow");

    /* 5 bytes = header(4) + pres0(1), no room for field data */
    uint8_t small_buf[5];
    iotdata_encoder_t small_enc;
    size_t out_len;
    /* WHERE the buffer runs out is mode-specific; THAT it is refused is not. The deferred mode
       writes nothing until encode_end, so only that call can fail. An ORDERED build lays the
       header and reserves the presence bytes in encode_begin and streams each field as it comes,
       so any of the three can be the one to run out. Both owe the caller a refusal rather than an
       overrun, and that is what is asserted here. */
    iotdata_status_t rc = iotdata_encode_begin(&small_enc, small_buf, 5, 0, 1, 1);
    if (rc == IOTDATA_OK)
        rc = iotdata_encode_battery(&small_enc, 50, false);
    if (rc == IOTDATA_OK)
        rc = iotdata_encode_end(&small_enc, &out_len);
    ASSERT_ERR(rc, IOTDATA_ERR_BUF_TOO_SMALL, "buf overflow");

    /* Buffer too small for even the header */
    ASSERT_ERR(iotdata_encode_begin(&small_enc, small_buf, 4, 0, 1, 1), IOTDATA_ERR_BUF_TOO_SMALL, "buf tiny");
    PASS();
}

/* =========================================================================
 * Section 5: Peek function
 * =========================================================================*/

static void test_peek_basic(void) {
    TEST("Peek basic");
    begin(0, 42, 1234);
    ASSERT_OK(iotdata_encode_battery(&enc, 50, false), "bat");
    finish();

    uint8_t v;
    uint16_t s, q;
    ASSERT_OK(iotdata_peek(pkt, pkt_len, &v, &s, &q), "peek");
    ASSERT_EQ(v, 0, "variant");
    ASSERT_EQ_U(s, 42, "station");
    ASSERT_EQ_U(q, 1234, "sequence");
    PASS();
}

static void test_peek_null_params(void) {
    TEST("Peek with NULL output params");
    begin(0, 10, 99);
    finish();

    /* All NULL except buf/len */
    ASSERT_OK(iotdata_peek(pkt, pkt_len, NULL, NULL, NULL), "all null");

    /* Partial NULL */
    uint8_t v;
    ASSERT_OK(iotdata_peek(pkt, pkt_len, &v, NULL, NULL), "var only");
    ASSERT_EQ(v, 0, "variant");

    uint16_t s;
    ASSERT_OK(iotdata_peek(pkt, pkt_len, NULL, &s, NULL), "station only");
    ASSERT_EQ_U(s, 10, "station");
    PASS();
}

static void test_peek_short_buffer(void) {
    TEST("Peek short buffer");

    uint8_t short_buf[] = { 0x00, 0x00, 0x00 };
    uint8_t v;
    ASSERT_ERR(iotdata_peek(short_buf, 3, &v, NULL, NULL), IOTDATA_ERR_DECODE_SHORT, "short");
    PASS();
}

static void test_peek_reserved_variant(void) {
    TEST("Peek reserved variant (15)");

    /* Variant 15 is reserved, and is what the mesh uses (IOTDATA_VARIANT_MESH). peek() must
       therefore SUCCEED and report it -- identifying a mesh frame is exactly what a gateway or
       relay peeks for. It is decode() that refuses to interpret it as a telemetry packet.
       Manually construct: variant=15 (0xF), station=0, sequence=0. */
    uint8_t bad[] = { 0xF0, 0x00, 0x00, 0x00, 0x00 };
    uint8_t v = 0;
    uint16_t station = 0xFFFF, sequence = 0xFFFF;
    ASSERT_OK(iotdata_peek(bad, 5, &v, &station, &sequence), "peek identifies, does not reject");
    ASSERT_EQ(v, IOTDATA_VARIANT_RESERVED, "variant reported");
    ASSERT_EQ(v, IOTDATA_VARIANT_MESH, "reserved variant is the mesh variant");
    ASSERT_EQ(station, 0, "station");

    iotdata_decoder_t d;
    ASSERT_ERR(iotdata_decode(bad, 5, &d), IOTDATA_ERR_DECODE_VARIANT, "decode refuses it");
    PASS();
}

/* =========================================================================
 * Section 6: TLV typed helpers
 * =========================================================================*/

static void test_tlv_multiple(void) {
    TEST("Multiple TLV entries in one packet");
    begin(0, 1, 37);

    ASSERT_OK(iotdata_encode_battery(&enc, 50, false), "bat");

    uint8_t kvbuf[64];
    iotdata_kvr_t kv;
    iotdata_kvr_init(&kv, kvbuf, sizeof(kvbuf));
    iotdata_kvr_add_str(&kv, 0x00, "100");
    ASSERT_OK(iotdata_encode_tlv(&enc, 0x01, kvbuf, (uint8_t)kv.len), "kvr tlv");

    uint8_t raw2[] = { 0x01, 0x02, 0x03 };
    ASSERT_OK(iotdata_encode_tlv(&enc, 0x22, raw2, 3), "raw tlv");

    ASSERT_OK(iotdata_encode_tlv_string(&enc, 0x23, "test data"), "str tlv");

    finish();
    decode_pkt();

    ASSERT_EQ(dec.tlv_count, 3, "count");
    ASSERT_EQ(dec.tlv[0].type, 0x01, "t0");
    ASSERT_EQ(dec.tlv[1].type, 0x22, "t1");
    ASSERT_EQ(dec.tlv[2].type, 0x23, "t2");
    PASS();
}

/* =========================================================================
 * Section 6b: TLV key-value payload codecs (kvr / kvs)
 * =========================================================================*/

static void test_kv_raw_round_trip(void) {
    TEST("kvr build + walk round-trip");

    uint8_t buf[128];
    iotdata_kvr_t kv;
    iotdata_kvr_init(&kv, buf, sizeof(buf));
    ASSERT_TRUE(iotdata_kvr_add_u8(&kv, 0x01, 0xAB), "add u8");
    ASSERT_TRUE(iotdata_kvr_add_u16(&kv, 0x02, 0x1234), "add u16");
    ASSERT_TRUE(iotdata_kvr_add_u32(&kv, 0x03, 0xDEADBEEFu), "add u32");
    ASSERT_TRUE(iotdata_kvr_add_i8(&kv, 0x04, -5), "add i8");
    ASSERT_TRUE(iotdata_kvr_add_str(&kv, 0x05, "1.4.2"), "add str");
    ASSERT_TRUE(iotdata_kvr_add_flag(&kv, 0x06), "add flag");
    ASSERT_TRUE(!kv.overflow, "no overflow");
    /* 1+2 + 2+2 + 4+2 + 1+2 + 5+2 + 0+2 */
    ASSERT_EQ((int)kv.len, 25, "len");

    size_t cur = 0;
    uint8_t k, n;
    const uint8_t *v;
    char sbuf[16];

    ASSERT_TRUE(iotdata_kvr_next(buf, kv.len, &cur, &k, &v, &n), "next 1");
    ASSERT_EQ(k, 0x01, "k1");
    ASSERT_EQ(iotdata_kvr_u8(v, n, 0), 0xAB, "v1");
    ASSERT_TRUE(iotdata_kvr_next(buf, kv.len, &cur, &k, &v, &n), "next 2");
    ASSERT_EQ(iotdata_kvr_u16(v, n, 0), 0x1234, "v2");
    ASSERT_TRUE(iotdata_kvr_next(buf, kv.len, &cur, &k, &v, &n), "next 3");
    ASSERT_TRUE(iotdata_kvr_u32(v, n, 0) == 0xDEADBEEFu, "v3");
    ASSERT_TRUE(iotdata_kvr_next(buf, kv.len, &cur, &k, &v, &n), "next 4");
    ASSERT_EQ(iotdata_kvr_i8(v, n, 0), -5, "v4 signed");
    ASSERT_TRUE(iotdata_kvr_next(buf, kv.len, &cur, &k, &v, &n), "next 5");
    ASSERT_EQ((int)iotdata_kvr_str(v, n, sbuf, sizeof(sbuf)), 5, "v5 len");
    ASSERT_EQ(strcmp(sbuf, "1.4.2"), 0, "v5 str (punctuation survives raw)");
    ASSERT_TRUE(iotdata_kvr_next(buf, kv.len, &cur, &k, &v, &n), "next 6");
    ASSERT_EQ(k, 0x06, "k6");
    ASSERT_EQ(n, 0, "v6 flag has no value");
    ASSERT_TRUE(!iotdata_kvr_next(buf, kv.len, &cur, &k, &v, &n), "end");
    PASS();
}

/* A kvr NESTED inside a kvr, which is how SETTINGS addresses a class and a form. The outer record's
   length is not known until the inner records are written, so open() reserves the byte and close()
   fills it in -- and the reader needs nothing new at all, because a value is bytes and kvr_next()
   already walks bytes. */
static void test_kv_raw_nested(void) {
    TEST("kvr nesting: open/close, and the reader needs no help");

    uint8_t buf[128];
    iotdata_kvr_t kv;
    iotdata_kvr_init(&kv, buf, sizeof(buf));
    ASSERT_TRUE(iotdata_kvr_add_u8(&kv, IOTDATA_NODE_SETTINGS_TOTAL, 2), "a plain record beside the nested ones");
    ASSERT_TRUE(iotdata_kvr_open(&kv, IOTDATA_NODE_SETTINGS_CLASS_DIAG), "open a class");
    ASSERT_TRUE(iotdata_kvr_add_u8(&kv, IOTDATA_NODE_SETTINGS_FORM, IOTDATA_NODE_SETTINGS_FORM_DIAG_BBOX), "declare the form");
    ASSERT_TRUE(iotdata_kvr_add_u32(&kv, 0x01, 65536u), "a row");
    ASSERT_TRUE(iotdata_kvr_add_u8(&kv, IOTDATA_NODE_SETTINGS_FORM, IOTDATA_NODE_SETTINGS_FORM_DIAG_CATS), "a SECOND form in the same record");
    ASSERT_TRUE(iotdata_kvr_add_str(&kv, 0x02, "LC,MSH"), "and its row");
    ASSERT_TRUE(iotdata_kvr_close(&kv), "close");
    ASSERT_TRUE(!kv.overflow && iotdata_kvr_balanced(&kv), "balanced, and nothing overflowed");

    /* THE OUTER WALK sees two records: a flat one and a class whose value is itself a kvr. */
    size_t cur = 0;
    uint8_t k, n;
    const uint8_t *v;
    ASSERT_TRUE(iotdata_kvr_next(buf, kv.len, &cur, &k, &v, &n), "outer 1");
    ASSERT_TRUE(k == IOTDATA_NODE_SETTINGS_TOTAL && !iotdata_node_settings_key_is_class(k), "the flat record is not a class");
    ASSERT_TRUE(iotdata_kvr_next(buf, kv.len, &cur, &k, &v, &n), "outer 2");
    ASSERT_TRUE(k == IOTDATA_NODE_SETTINGS_CLASS_DIAG && iotdata_node_settings_key_is_class(k), "and the second one is");
    ASSERT_TRUE(!iotdata_kvr_next(buf, kv.len, &cur, &k, &v, &n), "two records in all: the inner ones are inside the second");

    /* THE INNER WALK, through the walker that applies the sticky form -- the marker is consumed and
       never handed back as a row, so a caller cannot mistake it for one. */
    iotdata_node_settings_walk_t w;
    iotdata_node_settings_walk_init(&w, k, v, n);
    uint8_t row = 0, rlen = 0;
    const uint8_t *rval = NULL;
    ASSERT_TRUE(iotdata_node_settings_walk_next(&w, &row, &rval, &rlen), "inner 1");
    ASSERT_TRUE(row == 0x01 && w.form == IOTDATA_NODE_SETTINGS_FORM_DIAG_BBOX, "the first row is scoped to the form declared before it");
    ASSERT_EQ(iotdata_kvr_u32(rval, rlen, 0), 65536u, "and carries its value");
    ASSERT_TRUE(iotdata_node_settings_walk_next(&w, &row, &rval, &rlen), "inner 2");
    ASSERT_TRUE(row == 0x02 && w.form == IOTDATA_NODE_SETTINGS_FORM_DIAG_CATS, "AND THE SECOND ROW MOVED FORM, which is the whole of the sticky rule");
    ASSERT_TRUE(!iotdata_node_settings_walk_next(&w, &row, &rval, &rlen) && !w.bad, "then the end, cleanly");

    /* AN UNREADABLE MARKER STOPS THE WALK, where an unknown ROW would merely be skipped. The
       difference is not pedantry: skipping a row loses that row, skipping a marker MISDIRECTS every
       row after it onto whichever form was in scope before. */
    uint8_t bad[32];
    iotdata_kvr_t kb;
    iotdata_kvr_init(&kb, bad, sizeof(bad));
    (void)iotdata_kvr_add_u8(&kb, IOTDATA_NODE_SETTINGS_FORM, IOTDATA_NODE_SETTINGS_FORM_GATE_MQTT);
    (void)iotdata_kvr_add_u8(&kb, 0x05, 9);
    (void)iotdata_kvr_add_u16(&kb, IOTDATA_NODE_SETTINGS_FORM, 0x0102); /* two bytes: not a form */
    (void)iotdata_kvr_add_u8(&kb, 0x06, 9);
    iotdata_node_settings_walk_init(&w, IOTDATA_NODE_SETTINGS_CLASS_GATE, bad, kb.len);
    ASSERT_TRUE(iotdata_node_settings_walk_next(&w, &row, &rval, &rlen) && row == 0x05, "the rows before it walk normally");
    ASSERT_TRUE(!iotdata_node_settings_walk_next(&w, &row, &rval, &rlen), "and then the walk STOPS");
    ASSERT_TRUE(w.bad, "saying why, so the caller refuses the record instead of applying half of it");

    /* AN INNER RECORD OVER 255 BYTES CANNOT BE SAID, so close() refuses rather than truncating: the
       signal to emit fewer rows and send the rest as another record of the same class. */
    uint8_t big[512];
    iotdata_kvr_t kg;
    iotdata_kvr_init(&kg, big, sizeof(big));
    ASSERT_TRUE(iotdata_kvr_open(&kg, IOTDATA_NODE_SETTINGS_CLASS_MESH), "open");
    for (int i = 0; i < 42; i++)
        (void)iotdata_kvr_add_u32(&kg, (uint8_t)i, 0u); /* 42 * 6 == 252 */
    (void)iotdata_kvr_add_u8(&kg, 0xFE, 0u);            /* + 3 == 255, the largest value there is */
    ASSERT_TRUE(iotdata_kvr_close(&kg) && !kg.overflow, "exactly 255 bytes of rows fits: the boundary is not off by one");
    iotdata_kvr_init(&kg, big, sizeof(big));
    ASSERT_TRUE(iotdata_kvr_open(&kg, IOTDATA_NODE_SETTINGS_CLASS_MESH), "open again");
    for (int i = 0; i < 43; i++)
        (void)iotdata_kvr_add_u32(&kg, (uint8_t)i, 0u); /* 43 * 6 == 258, which a length byte cannot say */
    ASSERT_TRUE(!iotdata_kvr_close(&kg) && kg.overflow, "one row more: refused, and the flag is sticky");
    ASSERT_EQ(big[1], 0u, "and no plausible-looking length was left behind for a reader to walk into");

    /* AND THE BOOKKEEPING IS CHECKED BOTH WAYS. An unclosed record carries a length of zero, which
       reads as an empty one -- true of the bytes and a lie about what the caller meant. */
    iotdata_kvr_t ku;
    iotdata_kvr_init(&ku, buf, sizeof(buf));
    ASSERT_TRUE(iotdata_kvr_open(&ku, IOTDATA_NODE_SETTINGS_CLASS_STOR) && !iotdata_kvr_balanced(&ku), "an open record is not balanced");
    ASSERT_TRUE(!iotdata_kvr_close(&(iotdata_kvr_t){ .buf = buf, .size = sizeof(buf), .nest = 0u }), "and a close with no open is refused");
    PASS();
}

/* A LIST LONGER THAN ITS BUFFER. The builder below writes every kind of record there is, among them records inside a record, and
   knows nothing of buffers; what it leaves in them has to add up to what it writes when there is room for everything. */
static bool kv_list(iotdata_kvr_t *const kv) {
    bool ok = iotdata_kvr_add_u16(kv, 0x00, 0x0537);
    ok &= iotdata_kvr_add_flag(kv, 0x01);
    ok &= iotdata_kvr_open(kv, 0x42);
    ok &= iotdata_kvr_add_u8(kv, 0x00, 1);
    ok &= iotdata_kvr_open(kv, 0x43); /* and one inside that */
    ok &= iotdata_kvr_add_str(kv, 0x05, "abc");
    ok &= iotdata_kvr_close(kv);
    ok &= iotdata_kvr_add_u32(kv, 0x06, 0xDEADBEEFu);
    ok &= iotdata_kvr_close(kv);
    ok &= iotdata_kvr_add_str(kv, 0x02, "weather station");
    for (uint8_t i = 0; i < 12u; i++)
        ok &= iotdata_kvr_add_i8(kv, (uint8_t)(0x10u + i), (int8_t)(-i));
    ok &= iotdata_kvr_open(kv, 0x45); /* a narrower one of the same kind, which some part or other ends in the middle of */
    ok &= iotdata_kvr_open(kv, 0x46);
    ok &= iotdata_kvr_add_u16(kv, 0x07, 0x1234);
    ok &= iotdata_kvr_add_u8(kv, 0x08, 9);
    ok &= iotdata_kvr_close(kv);
    ok &= iotdata_kvr_close(kv);
    ok &= iotdata_kvr_open(kv, 0x44); /* an empty one */
    ok &= iotdata_kvr_close(kv);
    ok &= iotdata_kvr_add_flag(kv, 0x7F);
    return ok; /* false is for what is wrong, and not for what is in another part */
}

static void test_kv_raw_in_parts(void) {
    TEST("kvr: a list that takes several buffers");

    uint8_t whole[128], buf[128], got[128];
    iotdata_kvr_t kv;
    iotdata_kvr_init(&kv, whole, sizeof(whole));
    ASSERT_TRUE(kv_list(&kv), "a list is written");
    const size_t len = kv.len;
    ASSERT_TRUE(!kv.overflow && iotdata_kvr_balanced(&kv) && kv.offered == 0 && !kv.full, "in one buffer it is a kvr like any other, and nothing is counted");
    size_t cur = 0, widest = 0;
    unsigned records = 0;
    for (size_t was = 0; iotdata_kvr_next(whole, len, &cur, NULL, NULL, NULL); was = cur, records++)
        widest = (cur - was > widest) ? cur - was : widest;
    ASSERT_TRUE(records == 19u && widest == 18u, "nineteen records: what is inside one is not one of them, and the first of those is the widest");

    for (size_t size = widest; size <= len + 4u; size++) {
        size_t at = 0;
        unsigned parts = 0;
        uint16_t first = 0;
        do {
            memset(buf, 0xA5, sizeof(buf));
            iotdata_kvr_init_from(&kv, buf, size, first);
            ASSERT_TRUE(kv_list(&kv), "and no call that writes it is told that it failed");
            ASSERT_TRUE(!kv.overflow && iotdata_kvr_balanced(&kv) && kv.len <= size && buf[size] == 0xA5, "a part that does not hold everything is not an error, and it stays in its buffer");
            ASSERT_EQ(kv.offered, records, "every part knows how many there are in all");
            ASSERT_TRUE(kv.taken > 0 && at + kv.len <= sizeof(got), "every part has something in it");
            memcpy(&got[at], buf, kv.len);
            at += kv.len;
            first = (uint16_t)(first + kv.taken);
            parts++;
            /* as many as fit: the next record of the list would have gone over */
            cur = at;
            ASSERT_TRUE(kv.full == iotdata_kvr_next(whole, len, &cur, NULL, NULL, NULL) && (!kv.full || kv.len + (cur - at) > size), "and as many records as fit");
        } while (kv.full);
        ASSERT_TRUE(first == records && at == len && memcmp(got, whole, len) == 0, "together they are the list, byte for byte");
        ASSERT_TRUE((parts == 1) == (size >= len), "in one part exactly where one is enough");
    }

    /* A RECORD THAT FITS NO BUFFER OF THIS SIZE is seen by the part with nothing in it, at that record and not before */
    uint16_t first = 0;
    do {
        iotdata_kvr_init_from(&kv, buf, widest - 1u, first);
        (void)kv_list(&kv);
        first = (uint16_t)(first + kv.taken);
    } while (kv.full && kv.taken > 0);
    ASSERT_TRUE(first == 2 && kv.full && kv.taken == 0 && kv.len == 0 && !kv.overflow && kv.offered == records, "two records go, and the third never will");

    iotdata_kvr_init_from(&kv, buf, sizeof(buf), (uint16_t)records);
    (void)kv_list(&kv);
    ASSERT_TRUE(!kv.full && kv.taken == 0 && kv.len == 0, "past the end there is nothing, and that is not a lack of room");
    iotdata_kvr_init_from(&kv, NULL, 0, 0);
    ASSERT_TRUE(!iotdata_kvr_add_flag(&kv, 0x01) && kv.overflow, "and a list without a buffer is an error as it ever was");

    /* WHAT IS WRONG IN ANY KVR IS WRONG HERE: a text that no length can say, and a close without an open */
    static char text[IOTDATA_TLV_STR_LEN_MAX + 2u];
    memset(text, 'x', sizeof(text) - 1u);
    iotdata_kvr_init_from(&kv, buf, sizeof(buf), 0);
    ASSERT_TRUE(!iotdata_kvr_add_str(&kv, 0x01, text) && kv.overflow, "a text too long for a record");
    iotdata_kvr_init_from(&kv, buf, sizeof(buf), 0);
    ASSERT_TRUE(!iotdata_kvr_close(&kv) && kv.overflow, "and a close with no open");
    PASS();
}

static void test_kv_raw_robustness(void) {
    TEST("kvr width mismatch, unknown-key skip, overflow, truncation");

    uint8_t buf[64];
    iotdata_kvr_t kv;
    iotdata_kvr_init(&kv, buf, sizeof(buf));
    iotdata_kvr_add_u16(&kv, 0x01, 0x1234);
    iotdata_kvr_add_u32(&kv, 0x80, 0x11223344u); /* a proprietary key we will skip past */
    iotdata_kvr_add_u8(&kv, 0x02, 7);

    /* reading a key at the wrong width yields the default, not garbage */
    size_t cur = 0;
    uint8_t k, n;
    const uint8_t *v;
    ASSERT_TRUE(iotdata_kvr_next(buf, kv.len, &cur, &k, &v, &n), "n1");
    ASSERT_EQ(iotdata_kvr_u32(v, n, 99), 99, "u32 read of a u16 -> default");
    ASSERT_EQ(iotdata_kvr_u16(v, n, 0), 0x1234, "correct width still works");

    /* an unknown/proprietary key is skippable: the walk reaches the key after it */
    ASSERT_TRUE(iotdata_kvr_next(buf, kv.len, &cur, &k, &v, &n), "n2");
    ASSERT_TRUE(!iotdata_tlv_key_is_system(k), "0x80 is proprietary");
    ASSERT_TRUE(iotdata_kvr_next(buf, kv.len, &cur, &k, &v, &n), "n3 (skipped past)");
    ASSERT_EQ(k, 0x02, "k3");
    ASSERT_TRUE(iotdata_tlv_key_is_system(k), "0x02 is system");

    /* a truncated payload stops rather than running off the end */
    cur = 0;
    ASSERT_TRUE(!iotdata_kvr_next(buf, 3, &cur, &k, &v, &n), "truncated pair rejected");

    /* overflow is sticky and does not write past the buffer */
    uint8_t small[6];
    iotdata_kvr_t ov;
    iotdata_kvr_init(&ov, small, sizeof(small));
    ASSERT_TRUE(iotdata_kvr_add_u32(&ov, 0x01, 1), "fits");
    ASSERT_TRUE(!iotdata_kvr_add_u32(&ov, 0x02, 2), "does not fit");
    ASSERT_TRUE(ov.overflow, "overflow sticky");
    ASSERT_EQ((int)ov.len, 6, "len unchanged after failed add");
    PASS();
}

static void test_kv_raw_in_tlv(void) {
    TEST("kvr payload carried in a TLV, decoded and walked");
    begin(0, 1, 40);

    uint8_t kvbuf[64];
    iotdata_kvr_t kv;
    iotdata_kvr_init(&kv, kvbuf, sizeof(kvbuf));
    iotdata_kvr_add_u32(&kv, 0x00, 123456);
    iotdata_kvr_add_u16(&kv, 0x02, 42);
    ASSERT_OK(iotdata_encode_tlv(&enc, 0x02, kvbuf, (uint8_t)kv.len), "encode tlv");
    finish();
    decode_pkt();

    ASSERT_EQ(dec.tlv_count, 1, "count");
    ASSERT_EQ(dec.tlv[0].format, IOTDATA_TLV_FMT_RAW, "kvr rides in a RAW tlv");
    ASSERT_TRUE(iotdata_tlv_type_is_system(dec.tlv[0].type), "0x02 is a system type");

    size_t cur = 0;
    uint8_t k, n;
    const uint8_t *v;
    ASSERT_TRUE(iotdata_kvr_next(dec.tlv[0].raw, dec.tlv[0].length, &cur, &k, &v, &n), "walk 1");
    ASSERT_EQ(k, 0x00, "k1");
    ASSERT_TRUE(iotdata_kvr_u32(v, n, 0) == 123456u, "v1 survived the packet");
    ASSERT_TRUE(iotdata_kvr_next(dec.tlv[0].raw, dec.tlv[0].length, &cur, &k, &v, &n), "walk 2");
    ASSERT_EQ(iotdata_kvr_u16(v, n, 0), 42, "v2");
    ASSERT_TRUE(!iotdata_kvr_next(dec.tlv[0].raw, dec.tlv[0].length, &cur, &k, &v, &n), "end");
    PASS();
}

static void test_kv_string_round_trip(void) {
    TEST("kvs build + walk round-trip");

    char buf[128];
    iotdata_kvs_t kv;
    iotdata_kvs_init(&kv, buf, sizeof(buf));
    ASSERT_TRUE(iotdata_kvs_add(&kv, "firmware", "142"), "add 1");
    ASSERT_TRUE(iotdata_kvs_add(&kv, "hardware", "3"), "add 2");
    ASSERT_TRUE(!kv.overflow, "no overflow");
    ASSERT_EQ(strcmp(buf, "firmware 142 hardware 3"), 0, "wire form");

    size_t cur = 0, nl, vl;
    const char *nm, *val;
    ASSERT_TRUE(iotdata_kvs_next(buf, &cur, &nm, &nl, &val, &vl), "next 1");
    ASSERT_EQ((int)nl, 8, "name len");
    ASSERT_EQ(strncmp(nm, "firmware", nl), 0, "name");
    ASSERT_EQ(strncmp(val, "142", vl), 0, "value");
    ASSERT_TRUE(iotdata_kvs_next(buf, &cur, &nm, &nl, &val, &vl), "next 2");
    ASSERT_EQ(strncmp(nm, "hardware", nl), 0, "name 2");
    ASSERT_TRUE(!iotdata_kvs_next(buf, &cur, &nm, &nl, &val, &vl), "end");

    /* a dangling key with no value is malformed and must stop the walk, not read past */
    char odd[] = "a 1 b";
    cur = 0;
    ASSERT_TRUE(iotdata_kvs_next(odd, &cur, &nm, &nl, &val, &vl), "odd: first pair ok");
    ASSERT_TRUE(!iotdata_kvs_next(odd, &cur, &nm, &nl, &val, &vl), "odd: dangling key stops");

    /* kvs values must be 6-bit representable; punctuation is NOT (that is what kvr is for) */
    ASSERT_TRUE(!iotdata_issixbit('.'), "'.' not encodable in a string TLV");
    ASSERT_TRUE(!iotdata_issixbit('-'), "'-' not encodable in a string TLV");
    ASSERT_TRUE(iotdata_issixbit('A') && iotdata_issixbit('9') && iotdata_issixbit(' '), "alnum + space are");
    PASS();
}

/* =========================================================================
 * Section 6c: node system TLVs (iotdata_node.h)
 *
 * Deliberately minimal for now -- enough to pin the definitions down and give later work a
 * place to grow into.
 * =========================================================================*/

/* NULL-safe name comparison: a lookup that returns NULL has FAILED, and must not compare equal to
   another failed one. Two unnamed things are not the same thing. */
static bool _name_is(const char *const got, const char *const want) {
    return got != NULL && want != NULL && strcmp(got, want) == 0;
}

/* =========================================================================
 * The TLV block leads the payload (2026-12-16)
 * ========================================================================= */

/* READ A FRAME THE WAY AN INTERMEDIARY HAS TO: no variant map, no field widths, no library. That is
   the whole claim of the layout change and the only test that can make it -- every other test in
   this suite reaches the TLVs through a decoder that was built knowing the sender's variant, which
   is exactly the reader the change is NOT for. A relay carrying a sleepy sensor's telemetry has the
   sensor's bytes and nothing else, and it needs the RECEIVE advert riding on them to know when that
   sensor can be answered. */
static void test_tlv_leads_the_payload(void) {
    TEST("A reader with NO variant map finds the TLVs: they lead the payload");
    begin(0, 5, 42);
    /* fields spread over all three presence bytes, so the extension chain is really walked and not
       merely present: battery is slot 0, depth is slot 11, flags is slot 15. */
    ASSERT_OK(iotdata_encode_battery(&enc, 90, false), "battery (pres0)");
    ASSERT_OK(iotdata_encode_depth(&enc, 300), "depth (pres1)");
    ASSERT_OK(iotdata_encode_flags(&enc, 0x01), "flags (pres2)");
    const uint8_t payload[] = { 0xDE, 0xAD, 0xBE, 0xEF };
    ASSERT_OK(iotdata_encode_tlv(&enc, 0x09, payload, sizeof(payload)), "a TLV among them");
    finish();

    /* the header is a fixed 32 bits, so the presence chain starts at byte 4 and says its own length */
    const size_t pres_at = IOTDATA_HEADER_BITS / 8;
    size_t npres = 1;
    while (npres < IOTDATA_PRES_MAXIMUM && (pkt[pres_at + npres - 1] & IOTDATA_PRES_EXT))
        npres++;
    ASSERT_EQ_U(npres, 3u, "three presence bytes, so the chain is the thing being walked");
    ASSERT_TRUE((pkt[pres_at] & IOTDATA_PRES_TLV) != 0u, "and pres0 says a TLV is aboard");

    /* THE FIRST TLV HEADER IS THE FIRST TWO BYTES AFTER THE CHAIN. It is byte-aligned because the
       presence bytes are, and it is 16 bits: [fmt:1][type:6][more:1][length:8]. */
    const uint8_t *const t = pkt + pres_at + npres;
    ASSERT_EQ_U((unsigned)(t[0] >> 7), (unsigned)IOTDATA_TLV_FMT_RAW, "format");
    ASSERT_EQ_U((unsigned)((t[0] >> 1) & 0x3Fu), 0x09u, "type, read without asking anybody");
    ASSERT_EQ_U((unsigned)(t[0] & 1u), 0u, "and it is the only one, so MORE is clear");
    ASSERT_EQ_U((unsigned)t[1], sizeof(payload), "length");
    ASSERT_EQ(memcmp(t + 2, payload, sizeof(payload)), 0, "and the bytes themselves");

    /* and the library still reads the whole frame, fields included -- the point is that the TLVs
       came FIRST, not that anything else was given up to put them there. */
    decode_pkt();
    ASSERT_EQ_U(dec.tlv_count, 1u, "one TLV through the real decoder too");
    ASSERT_EQ_U(dec.tlv[0].type, 0x09u, "same type");
    ASSERT_TRUE(IOTDATA_FIELD_PRESENT(dec.fields, IOTDATA_FIELD_BATTERY), "battery still present");
    ASSERT_TRUE(IOTDATA_FIELD_PRESENT(dec.fields, IOTDATA_FIELD_DEPTH), "depth still present");
    ASSERT_TRUE(IOTDATA_FIELD_PRESENT(dec.fields, IOTDATA_FIELD_FLAGS), "flags still present");
    PASS();
}

/* A TLV BLOCK THAT IS NOT A WHOLE NUMBER OF BYTES, which only FMT_STRING's six-bit packing makes,
   and which nothing else in this suite produces WITH FIELDS BEHIND IT. It matters because the fields
   then start on a bit boundary -- and in IOTDATA_OPERATE_ORDERED the encoder has to shift fields
   already written by that same odd number of bits to open the gap. Without this the bit path of
   bits_move() is code that has never run. */
static void test_tlv_string_leaves_the_fields_unaligned(void) {
    TEST("An odd-sized TLV block still leaves the fields readable behind it");
    begin(0, 6, 43);
    ASSERT_OK(iotdata_encode_battery(&enc, 77, true), "battery");
    ASSERT_OK(iotdata_encode_depth(&enc, 900), "depth");
    ASSERT_OK(iotdata_encode_tlv_string(&enc, 0x0A, "abc"), "a 3-char string TLV: 18 bits of value");
    finish();

    decode_pkt();
    ASSERT_EQ_U(dec.tlv_count, 1u, "the TLV survived");
    ASSERT_EQ_U(dec.tlv[0].type, 0x0Au, "its type");
    ASSERT_EQ(strcmp(dec.tlv[0].str, "abc"), 0, "and its text");
    uint8_t pct = 0;
    bool charging = false;
    ASSERT_OK(iotdata_decode_battery(&dec, &pct, &charging), "battery reads back from behind it");
    ASSERT_EQ_U(pct, 77u, "percent");
    ASSERT_TRUE(charging, "charging");
    uint16_t depth = 0;
    ASSERT_OK(iotdata_decode_depth(&dec, &depth), "and depth after that");
    ASSERT_EQ_U(depth, 900u, "depth");
    PASS();
}

static void test_node_definitions(void) {
    TEST("Node system TLV definitions");

    /* THREE TYPES ARE ABSENT ON PURPOSE and for two different reasons. CONTENT is not a kvr at all,
       so it has no keydef to check. REQUEST and CONTROL are kvr but key by SUBJECT, so their
       vocabulary is the subject space rather than a table here. Both are asserted separately below. */
    const uint8_t types[] = { IOTDATA_NODE_TLV_VERSION, IOTDATA_NODE_TLV_VARIANT, IOTDATA_NODE_TLV_STATUS, IOTDATA_NODE_TLV_CONFIG, IOTDATA_NODE_TLV_DIAGNOSTICS };
    for (size_t i = 0; i < sizeof(types) / sizeof(types[0]); i++) {
        ASSERT_TRUE(iotdata_tlv_type_is_system(types[i]), "type is system");
        ASSERT_TRUE(iotdata_node_tlv_name(types[i]) != NULL, "type is named");
        size_t n = 0;
        const iotdata_node_keydef_t *tbl = iotdata_node_tlv_keys(types[i], &n);
        ASSERT_TRUE(tbl != NULL && n > 0, "type has keys");
        for (size_t k = 0; k < n; k++)
            ASSERT_TRUE(iotdata_tlv_key_is_system(tbl[k].key), "system keys have bit7 clear");
        /* Every TLV type is a SUBJECT, addressed by its own number rather than by arithmetic on
           it. That is what makes the proprietary half reachable too. */
        ASSERT_TRUE(iotdata_node_subject_is_type(types[i]), "a type is a subject");
    }
    /* DIAGNOSTICS TAKES CONTROLS since 2026-12-21 (I.88), and the high nibble is the kind: 0x0* data,
       0x1* control, 0x2* config. The widths are what a builder must send -- ENABLE and INJECT one
       byte, CLEAR and DUMP variable because their value may be absent. */
    ASSERT_TRUE(iotdata_node_diagnostics_key_kind(IOTDATA_NODE_DIAGNOSTICS_TYPE) == IOTDATA_NODE_DIAGNOSTICS_KIND_DATA && iotdata_node_diagnostics_key_kind(IOTDATA_NODE_DIAGNOSTICS_DATA) == IOTDATA_NODE_DIAGNOSTICS_KIND_DATA,
                "diagnostics: TYPE and DATA are data");
    ASSERT_TRUE(iotdata_node_diagnostics_key_kind(IOTDATA_NODE_DIAGNOSTICS_ENABLE) == IOTDATA_NODE_DIAGNOSTICS_KIND_CONTROL && iotdata_node_diagnostics_key_kind(IOTDATA_NODE_DIAGNOSTICS_CLEAR) == IOTDATA_NODE_DIAGNOSTICS_KIND_CONTROL &&
                    iotdata_node_diagnostics_key_kind(IOTDATA_NODE_DIAGNOSTICS_DUMP) == IOTDATA_NODE_DIAGNOSTICS_KIND_CONTROL && iotdata_node_diagnostics_key_kind(IOTDATA_NODE_DIAGNOSTICS_INJECT) == IOTDATA_NODE_DIAGNOSTICS_KIND_CONTROL,
                "diagnostics: the four verbs are controls");
    ASSERT_EQ(iotdata_node_tlv_key_width(IOTDATA_NODE_TLV_DIAGNOSTICS, IOTDATA_NODE_DIAGNOSTICS_ENABLE), 1, "diagnostics: ENABLE is one byte");
    ASSERT_EQ(iotdata_node_tlv_key_width(IOTDATA_NODE_TLV_DIAGNOSTICS, IOTDATA_NODE_DIAGNOSTICS_INJECT), 1, "diagnostics: INJECT is one byte");
    ASSERT_EQ(iotdata_node_tlv_key_width(IOTDATA_NODE_TLV_DIAGNOSTICS, IOTDATA_NODE_DIAGNOSTICS_CLEAR), IOTDATA_NODE_WIDTH_VARIABLE, "diagnostics: CLEAR's stamp is optional");
    ASSERT_EQ(iotdata_node_tlv_key_width(IOTDATA_NODE_TLV_DIAGNOSTICS, IOTDATA_NODE_DIAGNOSTICS_DUMP), IOTDATA_NODE_WIDTH_VARIABLE, "diagnostics: DUMP's span is optional");
    /* THE CONTROLS IN MATT'S ORDER (stage 4f): 0x10 and up, ENABLE, TRACE, FETCH, DUMP, CLEAR, INJECT, and nothing after */
    {
        static const uint8_t controls[] = { IOTDATA_NODE_DIAGNOSTICS_ENABLE, IOTDATA_NODE_DIAGNOSTICS_TRACE, IOTDATA_NODE_DIAGNOSTICS_FETCH, IOTDATA_NODE_DIAGNOSTICS_DUMP, IOTDATA_NODE_DIAGNOSTICS_CLEAR, IOTDATA_NODE_DIAGNOSTICS_INJECT };
        static const char *const names[] = { "enable", "trace", "fetch", "dump", "clear", "inject" };
        for (size_t i = 0; i < sizeof(controls); i++) {
            ASSERT_EQ(controls[i], 0x10 + (int)i, "diagnostics: the controls are 0x10 and up, in order");
            ASSERT_TRUE(iotdata_node_tlv_key_name(IOTDATA_NODE_TLV_DIAGNOSTICS, controls[i]) != NULL && strcmp(iotdata_node_tlv_key_name(IOTDATA_NODE_TLV_DIAGNOSTICS, controls[i]), names[i]) == 0, "diagnostics: a control's name");
        }
        ASSERT_TRUE(iotdata_node_tlv_key_name(IOTDATA_NODE_TLV_DIAGNOSTICS, (uint8_t)(IOTDATA_NODE_DIAGNOSTICS_INJECT + 1)) == NULL, "diagnostics: and no seventh control");
    }
    ASSERT_TRUE(iotdata_node_subject_from_name("recorder") < 0, "and RECORDER is no longer a subject anybody can name");
    /* AND THE RECORDER'S SETTINGS, 0x2* (stage 1b): config by their nibble, named as the gateway's rows were, ENABLED one byte and the
       three bounds four. The names are what `diag max-records` and `diag-set max-records=...` resolve, so a rename breaks a tool. */
    {
        static const struct {
            uint8_t key;
            const char *name;
            int width;
        } settings[] = {
            { IOTDATA_NODE_DIAGNOSTICS_ENABLED, "enabled", 1 },
            { IOTDATA_NODE_DIAGNOSTICS_MAX_SECONDS, "max-seconds", 4 }, /* before MAX_RECORDS since stage 4f */
            { IOTDATA_NODE_DIAGNOSTICS_MAX_RECORDS, "max-records", 4 },
            { IOTDATA_NODE_DIAGNOSTICS_MAX_BYTES, "max-bytes", 4 },
            { IOTDATA_NODE_DIAGNOSTICS_DATA_DEFAULT, "data-default", 2 }, /* stage 3b as report-max; stage 4f */
            { IOTDATA_NODE_DIAGNOSTICS_DETAIL, "detail", 2 },
            { IOTDATA_NODE_DIAGNOSTICS_FILTER, "filter", IOTDATA_NODE_WIDTH_VARIABLE }, /* 2026-12-22: a string */
        };
        for (size_t i = 0; i < sizeof(settings) / sizeof(settings[0]); i++) {
            ASSERT_EQ(settings[i].key, 0x20 + (int)i, "diagnostics: the settings are 0x20 and up, in order");
            ASSERT_TRUE(iotdata_node_diagnostics_key_kind(settings[i].key) == IOTDATA_NODE_DIAGNOSTICS_KIND_CONFIG, "diagnostics: a setting is config by its nibble");
            ASSERT_EQ(iotdata_node_tlv_key_width(IOTDATA_NODE_TLV_DIAGNOSTICS, settings[i].key), settings[i].width, "diagnostics: a setting's width");
            ASSERT_TRUE(iotdata_node_tlv_key_name(IOTDATA_NODE_TLV_DIAGNOSTICS, settings[i].key) != NULL && strcmp(iotdata_node_tlv_key_name(IOTDATA_NODE_TLV_DIAGNOSTICS, settings[i].key), settings[i].name) == 0,
                        "diagnostics: a setting's name");
            ASSERT_EQ(iotdata_node_tlv_key_from_name(IOTDATA_NODE_TLV_DIAGNOSTICS, settings[i].name), (int)settings[i].key, "diagnostics: and the name finds the key");
        }
        ASSERT_TRUE(iotdata_node_tlv_key_name(IOTDATA_NODE_TLV_DIAGNOSTICS, (uint8_t)(IOTDATA_NODE_DIAGNOSTICS_FILTER + 1)) == NULL, "diagnostics: and there is no eighth");
        /* FILTER's grammar (2026-12-22): one sign for the list, 1..16 tags of 1..8 of A-Z 0-9 _, 48 at most -- every door asks this one function */
        static const struct {
            const char *text;
            bool ok;
        } filters[] = {
            { "", true },       { "+FTX", true },       { "+FTX,FRX", true },  { "-ND,LC", true }, { "+A_1", true },        { "FTX", false },      { "+", false },
            { "+FTX,", false }, { "+FTX,,FRX", false }, { "+FTX,-ND", false }, { "+ftx", false },  { "+ABCDEFGHI", false }, { "+FTX FRX", false }, { "*FTX", false },
        };
        for (size_t i = 0; i < sizeof(filters) / sizeof(filters[0]); i++)
            ASSERT_TRUE((iotdata_node_diagnostics_filter_check(filters[i].text, strlen(filters[i].text)) == NULL) == filters[i].ok, "diagnostics: a filter is taken or refused by its grammar");
        char longest[IOTDATA_NODE_DIAGNOSTICS_FILTER_MAX + 2u];
        memset(longest, 0, sizeof(longest));
        longest[0] = '-';
        for (size_t i = 1; i < IOTDATA_NODE_DIAGNOSTICS_FILTER_MAX; i += 3u) /* "-AA,AA,...": 16 tags of two, 48 characters */
            memcpy(&longest[i], (i + 3u < IOTDATA_NODE_DIAGNOSTICS_FILTER_MAX) ? "AA," : "AA", (i + 3u < IOTDATA_NODE_DIAGNOSTICS_FILTER_MAX) ? 3u : 2u);
        ASSERT_TRUE(strlen(longest) == IOTDATA_NODE_DIAGNOSTICS_FILTER_MAX && iotdata_node_diagnostics_filter_check(longest, strlen(longest)) == NULL, "diagnostics: a filter of 48 characters and 16 tags is taken");
        longest[strlen(longest)] = 'A';
        ASSERT_TRUE(iotdata_node_diagnostics_filter_check(longest, strlen(longest)) != NULL, "diagnostics: and one character more is refused");
    }
    /* AND THE RECORDER'S STATE, 0x02..0x07 (stage 4b; in this order since stage 4f, with the clock among it): data by their nibble,
       among the default keys -- and the records ONLY where DATA is named, which an empty selection does not do. The one place
       "empty admits everything" is not the answer. */
    {
        static const struct {
            uint8_t key;
            const char *name;
            int width;
        } state[] = {
            { IOTDATA_NODE_DIAGNOSTICS_STATE, "state", 1 }, { IOTDATA_NODE_DIAGNOSTICS_SYNC, "sync", IOTDATA_NODE_WIDTH_VARIABLE }, /* eight bytes, and a later field at the end */
            { IOTDATA_NODE_DIAGNOSTICS_HELD, "held", 4 },   { IOTDATA_NODE_DIAGNOSTICS_OLDEST, "oldest", 4 },
            { IOTDATA_NODE_DIAGNOSTICS_NEXT, "next", 4 }, /* stage 4e: what SYNC carried as its first field */
            { IOTDATA_NODE_DIAGNOSTICS_MARK, "mark", 4 },
        };
        for (size_t i = 0; i < sizeof(state) / sizeof(state[0]); i++) {
            ASSERT_EQ(state[i].key, 0x02 + (int)i, "diagnostics: the state is 0x02 and up, in order");
            ASSERT_TRUE(iotdata_node_diagnostics_key_kind(state[i].key) == IOTDATA_NODE_DIAGNOSTICS_KIND_DATA, "diagnostics: the state is data by its nibble");
            ASSERT_EQ(iotdata_node_tlv_key_width(IOTDATA_NODE_TLV_DIAGNOSTICS, state[i].key), state[i].width, "diagnostics: the state's width");
            ASSERT_TRUE(iotdata_node_tlv_key_name(IOTDATA_NODE_TLV_DIAGNOSTICS, state[i].key) != NULL && strcmp(iotdata_node_tlv_key_name(IOTDATA_NODE_TLV_DIAGNOSTICS, state[i].key), state[i].name) == 0, "diagnostics: the state's name");
            ASSERT_EQ(iotdata_node_tlv_key_from_name(IOTDATA_NODE_TLV_DIAGNOSTICS, state[i].name), (int)state[i].key, "diagnostics: and the name finds the key");
        }
        ASSERT_TRUE(iotdata_node_tlv_key_name(IOTDATA_NODE_TLV_DIAGNOSTICS, (uint8_t)(IOTDATA_NODE_DIAGNOSTICS_MARK + 1)) == NULL, "diagnostics: and nothing after the mark");
        ASSERT_TRUE(IOTDATA_NODE_DIAGNOSTICS_STATE_NOT_STARTED == 0 && IOTDATA_NODE_DIAGNOSTICS_STATE_RECORDING == 1 && IOTDATA_NODE_DIAGNOSTICS_STATE_STOPPED == 2, "diagnostics: not started, recording, stopped");
        static const uint8_t data[] = { IOTDATA_NODE_DIAGNOSTICS_DATA }, sync[] = { IOTDATA_NODE_DIAGNOSTICS_SYNC }, both[] = { IOTDATA_NODE_DIAGNOSTICS_SYNC, IOTDATA_NODE_DIAGNOSTICS_DATA };
        ASSERT_TRUE(!iotdata_node_diagnostics_names_data(NULL, 0u) && !iotdata_node_diagnostics_names_data(data, 0u), "diagnostics: an empty selection names no records");
        ASSERT_TRUE(iotdata_node_select_has_key(NULL, 0u, IOTDATA_NODE_DIAGNOSTICS_DATA), "though it admits every key, DATA among them, as everywhere");
        ASSERT_TRUE(iotdata_node_diagnostics_names_data(data, 1u) && iotdata_node_diagnostics_names_data(both, 2u), "diagnostics: one naming DATA does, alone or among others");
        ASSERT_TRUE(!iotdata_node_diagnostics_names_data(sync, 1u), "and one naming anything else does not");
        ASSERT_TRUE(!iotdata_node_diagnostics_names_data(NULL, 1u), "nor a length with no bytes behind it");
    }

    /* SYSTEM_COUNT has to span exactly the named types: one short and a node sizing per-type state
       from it indexes off the end, one long and it reserves a slot for a type that does not exist.
       Adding a type without moving SYSTEM_LAST is the mistake this catches. */
    ASSERT_EQ(IOTDATA_NODE_TLV_SYSTEM_COUNT, IOTDATA_NODE_TLV_SYSTEM_LAST + 1, "count spans the last type");
    ASSERT_TRUE(iotdata_node_tlv_name(IOTDATA_NODE_TLV_SYSTEM_COUNT - 1) != NULL, "the last type is named");
    ASSERT_TRUE(iotdata_node_tlv_name(IOTDATA_NODE_TLV_SYSTEM_COUNT) == NULL, "and nothing beyond it is");
    /* The keyless types: named and system, but packed or opaque rather than a kvr. */
    size_t nk = 1;
    ASSERT_TRUE(iotdata_node_tlv_name(IOTDATA_NODE_TLV_CONTENT) != NULL && iotdata_node_tlv_keys(IOTDATA_NODE_TLV_CONTENT, &nk) == NULL && nk == 0, "CONTENT is packed, not a kvr");
    nk = 1;
    ASSERT_TRUE(iotdata_node_tlv_name(IOTDATA_NODE_TLV_DISCRIMINATOR) != NULL && iotdata_node_tlv_keys(IOTDATA_NODE_TLV_DISCRIMINATOR, &nk) == NULL && nk == 0, "DISCRIMINATOR is opaque");
    /* The type space is CONTIGUOUS: every number inside the count is a type. The mesh tables left
       holes at 0x08..0x0A when they became STATUS keys, and DISCRIMINATOR moved down to close
       them, so a hole reappearing means a type was retired without the count being closed up. */
    for (uint8_t t = 0; t < IOTDATA_NODE_TLV_SYSTEM_COUNT; t++)
        ASSERT_TRUE(iotdata_node_tlv_name(t) != NULL, "every type inside the count is named");
    ASSERT_EQ(IOTDATA_NODE_TLV_SYSTEM_COUNT, 0x0B, "eleven types, packed from zero");

    /* NO KEYS OF THEIR OWN, for two DIFFERENT reasons -- which is the point of splitting this
       assertion in two (2026-12-06).
       REQUEST's keys are SUBJECTS (2026-11-27). These were two keys of one CONTROL type, then one
       fixed key each of two types for a day, and the fixed key was a byte that was always the same
       byte -- so it is gone and the subject took its place. THE TABLE IS ABSENT RATHER THAN EMPTY,
       and that is the claim: a vendor subject at 0x90 is a valid key, so no table here could ever
       list the vocabulary.
       CONTROL's keys are the APPLICATION's, which is a stronger statement than "not tabulated
       here": there is nothing to tabulate anywhere in this library, and nothing to NAME either. */
    size_t nc = 1, nr = 1;
    ASSERT_TRUE(iotdata_node_tlv_keys(IOTDATA_NODE_TLV_CONTROL, &nc) == NULL && nc == 0, "CONTROL has no key table: its keys are the application's");
    ASSERT_TRUE(iotdata_node_tlv_keys(IOTDATA_NODE_TLV_REQUEST, &nr) == NULL && nr == 0, "nor does REQUEST: its keys are subjects");
    ASSERT_TRUE(iotdata_node_tlv_keys_by_subject(IOTDATA_NODE_TLV_REQUEST), "REQUEST says its keys are subjects");

    /* AND CONTROL MUST SAY THE OPPOSITE, which is the regression that published a wrong name. While
       CONTROL was in that predicate, a CONTROL key was resolved through the SUBJECT table -- so the
       relay's application command, key 0x00, came back named "receive", because 0x00 is the RECEIVE
       TLV. Naming an application key with a protocol name is worse than leaving it unnamed: a
       manager is told the node accepts a command it has never heard of. */
    ASSERT_TRUE(!iotdata_node_tlv_keys_by_subject(IOTDATA_NODE_TLV_CONTROL), "CONTROL does NOT: an application key is not a subject");
    ASSERT_TRUE(iotdata_node_tlv_key_name(IOTDATA_NODE_TLV_CONTROL, 0x00) == NULL, "so an application key has NO name here -- not a wrong one");
    ASSERT_TRUE(iotdata_node_tlv_key_name(IOTDATA_NODE_TLV_CONTROL, IOTDATA_NODE_SUBJECT_NODE) == NULL, "and 0x40 is an ordinary application key, not the NODE subsystem");
    ASSERT_TRUE(iotdata_node_tlv_key_name(IOTDATA_NODE_TLV_REQUEST, 0x00) != NULL, "while a REQUEST key still names its subject");
    ASSERT_TRUE(!iotdata_node_tlv_keys_by_subject(IOTDATA_NODE_TLV_STATUS) && !iotdata_node_tlv_keys_by_subject(IOTDATA_NODE_TLV_CONTENT), "while no other type does -- not even the keyless one");

    /* AND THE LOOKUPS ROUTE TO THE SUBJECT VOCABULARY, so a caller of the three key functions needs
       to know none of the above. This is the whole of what replaced the two key tables. */
    ASSERT_TRUE(_name_is(iotdata_node_tlv_key_name(IOTDATA_NODE_TLV_REQUEST, IOTDATA_NODE_TLV_VERSION), "version"), "a REQUEST key is named by its subject");
    ASSERT_TRUE(_name_is(iotdata_node_tlv_key_name(IOTDATA_NODE_TLV_REQUEST, IOTDATA_NODE_SUBJECT_MESH), "mesh"), "and so is a REQUEST key that is a SUBSYSTEM rather than a type");
    ASSERT_EQ(iotdata_node_tlv_key_from_name(IOTDATA_NODE_TLV_REQUEST, "status"), (int)IOTDATA_NODE_TLV_STATUS, "the inverse holds, which is what makes `requ status` parse");
    ASSERT_EQ(iotdata_node_tlv_key_from_name(IOTDATA_NODE_TLV_REQUEST, "node"), (int)IOTDATA_NODE_SUBJECT_NODE, "and `requ node` with it -- the subsystems parse by name too");
    /* AND CONTROL PARSES NO NAME AT ALL, which is the inverse of having none: `ctrl node` used to
       resolve to subject 0x40, so a word meant for the platform would have been sent as an
       application key. An application command is addressed by its NUMBER (`ctrl-send 0x00=03`). */
    ASSERT_EQ(iotdata_node_tlv_key_from_name(IOTDATA_NODE_TLV_CONTROL, "node"), -1, "while CONTROL resolves no name: an application key has a number, not a word");
    ASSERT_EQ(iotdata_node_tlv_key_from_name(IOTDATA_NODE_TLV_REQUEST, "nonesuch"), -1, "a word that is no subject resolves to nothing");

    /* EVERY DECLARED SETTINGS KEY HAS A KEYDEF, which is not a tautology -- `filter` was defined as
       key 0x03 and used on hardware for a day with no row in the table, so a published policy
       rendered as "0x03" and `sett filter` resolved to nothing. Only the READ direction broke,
       because the gateway hand-parses `filter=` on the write side, and nothing asserted the read.
       A key without its keydef is invisible to every name-driven path at once. */
    ASSERT_TRUE(_name_is(iotdata_node_tlv_key_name(IOTDATA_NODE_TLV_SETTINGS, IOTDATA_NODE_SETTINGS_STATION), "station"), "settings key: station");
    ASSERT_TRUE(_name_is(iotdata_node_tlv_key_name(IOTDATA_NODE_TLV_SETTINGS, IOTDATA_NODE_SETTINGS_REPORT), "report"), "settings key: report");
    ASSERT_TRUE(_name_is(iotdata_node_tlv_key_name(IOTDATA_NODE_TLV_SETTINGS, IOTDATA_NODE_SETTINGS_TOTAL), "total"), "settings key: total");
    ASSERT_TRUE(_name_is(iotdata_node_tlv_key_name(IOTDATA_NODE_TLV_SETTINGS, IOTDATA_NODE_SETTINGS_FILTER), "filter"), "settings key: filter -- the one that was missing");
    ASSERT_EQ(iotdata_node_tlv_key_from_name(IOTDATA_NODE_TLV_SETTINGS, "filter"), (int)IOTDATA_NODE_SETTINGS_FILTER, "and it resolves BY NAME, which is the direction that was broken");
    /* AND SETTINGS NAMES ITS OWN KEYS, never through the subject vocabulary. This is what makes a
       SETTINGS key space independent of the subject space: `diag` as a settings key could never
       collide with DIAGNOSTICS as a subject, because these two tables are not the same table. */
    ASSERT_TRUE(!iotdata_node_tlv_keys_by_subject(IOTDATA_NODE_TLV_SETTINGS), "SETTINGS keys are its own, not subjects");

    /* THE CLASS AND FORM VOCABULARY, both directions off one table per class -- which is the whole
       point of there being one table: `filter` proved that a name resolvable in one direction and
       not the other is a bug nothing notices until an operator types the word. */
    ASSERT_TRUE(_name_is(iotdata_node_settings_class_name(IOTDATA_NODE_SETTINGS_CLASS_DIAG), "diag"), "class name: diag");
    ASSERT_TRUE(_name_is(iotdata_node_settings_class_name(IOTDATA_NODE_SETTINGS_CLASS_RADI), "radi"), "class name: radi");
    ASSERT_EQ(iotdata_node_settings_class_by_name("diag", 4), (int)IOTDATA_NODE_SETTINGS_CLASS_DIAG, "and back again");
    ASSERT_EQ(iotdata_node_settings_class_by_name("diagnostics", 11), 0, "a word that is no class resolves to nothing -- NOT to the subject of the same name");
    ASSERT_TRUE(iotdata_node_settings_class_name(0x80) == NULL && !iotdata_node_settings_key_is_class(0x80), "the device's half is never claimed here");
    ASSERT_TRUE(!iotdata_node_settings_key_is_class(IOTDATA_NODE_SETTINGS_TOTAL), "and TOTAL is a fact about the answer, not a class");
    /* THE 0x40 BOUNDARY IS ASSERTED, NOT MERELY WRITTEN DOWN: 0x00..0x3F is left clear across this
       protocol for keys that mean a NODE TLV, so a class allocated into that block would quietly
       spend a number the space is holding for something else. A convention nothing checks is a
       comment, and the next person to add a class will not have read it. */
    {
        bool in_class_block = true, low_block_clear = true;
        for (size_t i = 0; i < sizeof(iotdata_node_settings_classes) / sizeof(iotdata_node_settings_classes[0]); i++)
            if (iotdata_node_settings_classes[i].id < 0x40u || iotdata_node_settings_classes[i].id > 0x7Fu)
                in_class_block = false;
        for (uint8_t k = 0x00u; k < 0x40u; k++)
            if (iotdata_node_settings_key_is_class(k))
                low_block_clear = false;
        ASSERT_TRUE(in_class_block, "every class sits in 0x40..0x7F");
        ASSERT_TRUE(low_block_clear, "and nothing below 0x40 is a class: that block belongs to the TLV-keyed half");
    }
    for (uint8_t c = IOTDATA_NODE_SETTINGS_CLASS_FIRST; c <= IOTDATA_NODE_SETTINGS_CLASS_LAST; c++) {
        size_t n = 0;
        const iotdata_node_settings_named_t *const t = iotdata_node_settings_forms(c, &n);
        bool round_trips = (t != NULL && n > 0u && iotdata_node_settings_class_name(c) != NULL);
        for (size_t i = 0; round_trips && i < n; i++)
            round_trips = (t[i].id != IOTDATA_NODE_SETTINGS_FORM_CLASS)                                      /* 0 is "the class itself", never a form */
                          && _name_is(iotdata_node_settings_form_name(c, t[i].id), t[i].name)                /* byte to name */
                          && iotdata_node_settings_form_by_name(c, t[i].name, strlen(t[i].name)) == t[i].id; /* and name to byte */
        ASSERT_TRUE(round_trips, "every class is named, has at least one form, and every form round-trips");
    }
    /* A FORM IS SCOPED TO ITS CLASS, which is what makes a short vocabulary possible at all: `conf`
       is the mesh's and `cats` is diag's, and neither leaks into the other's space. */
    ASSERT_EQ(iotdata_node_settings_form_by_name(IOTDATA_NODE_SETTINGS_CLASS_DIAG, "conf", 4), 0, "a form of another class does not resolve here");
    ASSERT_EQ(iotdata_node_settings_form_by_name(IOTDATA_NODE_SETTINGS_CLASS_MESH, "conf", 4), (int)IOTDATA_NODE_SETTINGS_FORM_MESH_CONF, "where it is this class's, it does");

    /* THE PATH GRAMMAR. A path that stops short is a NARROWING and not an error -- that is what a
       read asks with -- but a path naming something that does not exist is refused rather than
       widened to the part that did parse, because quietly reading or writing a whole class when an
       operator named one form of it is the worst available answer. */
    iotdata_node_settings_path_t p;
    ASSERT_TRUE(iotdata_node_settings_path_parse("diag", &p) && p.class_ == IOTDATA_NODE_SETTINGS_CLASS_DIAG && p.form == IOTDATA_NODE_SETTINGS_FORM_CLASS && p.row == NULL, "`diag`: the whole class");
    ASSERT_TRUE(iotdata_node_settings_path_parse("diag/bbox", &p) && p.form == IOTDATA_NODE_SETTINGS_FORM_DIAG_BBOX && p.row == NULL, "`diag/bbox`: the whole form");
    ASSERT_TRUE(iotdata_node_settings_path_parse("diag/bbox/max_bytes", &p) && p.row_len == 9u && strncmp(p.row, "max_bytes", 9) == 0, "`diag/bbox/max_bytes`: and the row comes back UNRESOLVED, for whoever holds the rows");
    ASSERT_TRUE(!iotdata_node_settings_path_parse("nope/bbox", &p), "an unknown class refuses the whole path");
    ASSERT_TRUE(!iotdata_node_settings_path_parse("diag/nope", &p), "an unknown form refuses too -- it does not fall back to the class");
    ASSERT_TRUE(!iotdata_node_settings_path_parse("diag/bbox/", &p), "a trailing separator named a row and then did not");
    ASSERT_TRUE(!iotdata_node_settings_path_parse(NULL, &p) && !iotdata_node_settings_path_parse("diag", NULL), "and neither pointer may be NULL");
    char pbuf[IOTDATA_NODE_SETTINGS_PATH_MAX];
    ASSERT_TRUE(_name_is(iotdata_node_settings_path_fmt(IOTDATA_NODE_SETTINGS_CLASS_RADI, IOTDATA_NODE_SETTINGS_FORM_RADI_LORA_E22, NULL, pbuf, sizeof(pbuf)), "radi/lora-e22"), "formatted back, the form named as the part it is");
    ASSERT_TRUE(_name_is(iotdata_node_settings_path_fmt(IOTDATA_NODE_SETTINGS_CLASS_GATE, IOTDATA_NODE_SETTINGS_FORM_GATE_MQTT, "broker_url", pbuf, sizeof(pbuf)), "gate/mqtt/broker_url"), "and with a row on the end");
    ASSERT_TRUE(_name_is(iotdata_node_settings_path_fmt(IOTDATA_NODE_SETTINGS_CLASS_GATE, IOTDATA_NODE_SETTINGS_FORM_CLASS, "ignored", pbuf, sizeof(pbuf)), "gate"),
                "a form of 0 prints the class alone, so a printed path always parses back");
    ASSERT_TRUE(_name_is(iotdata_node_settings_path_fmt(0x8Au, 0x01u, NULL, pbuf, sizeof(pbuf)), "0x8A"), "an unnamed class prints as hex rather than being guessed at");
    ASSERT_TRUE(_name_is(iotdata_node_settings_path_fmt(IOTDATA_NODE_SETTINGS_CLASS_RADI, IOTDATA_NODE_SETTINGS_FORM_RADI_LORA_E22, NULL, pbuf, 6), "radi/"), "a short buffer clamps and still terminates");
    ASSERT_EQ(iotdata_node_tlv_key_width(IOTDATA_NODE_TLV_REQUEST, IOTDATA_NODE_TLV_VERSION), IOTDATA_NODE_WIDTH_VARIABLE, "every subject key is variable width");
    ASSERT_EQ(iotdata_node_tlv_key_width(IOTDATA_NODE_TLV_REQUEST, 0x90), IOTDATA_NODE_WIDTH_VARIABLE, "a proprietary subject key included");
    ASSERT_EQ(iotdata_node_tlv_key_width(IOTDATA_NODE_TLV_CONTROL, 0x00), IOTDATA_NODE_WIDTH_VARIABLE, "and an application key is variable too: this library cannot know what one takes");

    /* ONE TYPE OWNS THE SUBJECT SPACE, and the SUBJECT'S RANGE says how to read a value (2026-12-06).
       Below 0x40 a subject is a report and its value is a SELECTION; at or above it the subject is a
       SUBSYSTEM and its value is [action][args]. This used to be a list of five subjects, three of
       which bore reports AND verbs -- so the test asserted "NODE and DIAGNOSTICS bear verbs" and the
       header apologised that a subject bearing both could not be told apart. Neither is true now.
       THE TWO TYPES NO LONGER SHARE THE SPACE, and the assertion that they did was here until the
       verbs moved: `key_name(CONTROL, STATUS)` and `key_name(REQUEST, STATUS)` had to agree, because
       a subject was a subject whichever type carried it. Now only REQUEST carries one, so the claim
       is the opposite -- the range is the ONLY discriminator and it lives in one type. */
    ASSERT_TRUE(iotdata_node_subject_has_selection(IOTDATA_NODE_TLV_STATUS) && !iotdata_node_subject_has_action(IOTDATA_NODE_TLV_STATUS), "a report subject is selected, not told");
    ASSERT_TRUE(iotdata_node_subject_has_action(IOTDATA_NODE_SUBJECT_NODE) && iotdata_node_subject_has_action(IOTDATA_NODE_SUBJECT_MESH) && iotdata_node_subject_has_action(IOTDATA_NODE_SUBJECT_STORE),
                "every subsystem bears verbs: NODE, MESH, STORE (RECORDER's are DIAGNOSTICS keys since 2026-12-21, I.88)");
    ASSERT_TRUE(!iotdata_node_subject_has_action(IOTDATA_NODE_TLV_DIAGNOSTICS) && !iotdata_node_subject_has_action(IOTDATA_NODE_TLV_CONTENT) && !iotdata_node_subject_has_action(IOTDATA_NODE_TLV_STATUS),
                "and a REPORT type bears none -- DIAGNOSTICS is what the RECORDER produces, not a thing you tell");
    ASSERT_TRUE(!iotdata_node_subject_has_action(IOTDATA_NODE_TLV_VERSION) && !iotdata_node_subject_has_action(IOTDATA_NODE_TLV_SETTINGS), "VERSION and SETTINGS do not, so a request misrouted into the CONTROL arm is refused");
    ASSERT_TRUE(iotdata_node_subject_has_action(IOTDATA_NODE_SUBJECT_PROPRIETARY), "and the implementer's half always does: we cannot know what it defines");
    /* COMPLEMENTARY OVER THE WHOLE BYTE, which is what makes the range a discriminator rather than a
       guard: every subject is selected or told, exactly one of the two, with no subject in neither
       and none in both. A new subsystem number cannot be forgotten, because there is no list. */
    for (unsigned sub = 0; sub <= 0xFFu; sub++)
        if (iotdata_node_subject_has_action((uint8_t)sub) == iotdata_node_subject_has_selection((uint8_t)sub)) {
            ASSERT_TRUE(false, "a subject is either selected or told, never both and never neither");
            break;
        }

    /* THE SUBJECT VOCABULARY IS DERIVED, not a second list: a type is named by iotdata_node_tlv_name
       and only the non-type subjects are spelled out. A type added without a subject row is
       therefore impossible, which is the mistake this would otherwise be waiting to catch. */
    for (uint8_t t = 0; t < IOTDATA_NODE_TLV_SYSTEM_COUNT; t++)
        ASSERT_TRUE(_name_is(iotdata_node_subject_name(t), iotdata_node_tlv_name(t)), "every type names itself as a subject");
    ASSERT_TRUE(iotdata_node_subject_name(0x7F) == NULL, "an unassigned system subject is unnamed");
    ASSERT_EQ(iotdata_node_subject_from_name("mesh"), (int)IOTDATA_NODE_SUBJECT_MESH, "and the non-type subjects round trip");
    ASSERT_EQ(iotdata_node_subject_from_name("node"), (int)IOTDATA_NODE_SUBJECT_NODE, "both of them");
    ASSERT_TRUE(iotdata_node_tlv_from_name("request") == (int)IOTDATA_NODE_TLV_REQUEST, "and `request` names the type, so a reporting rule can carry it");

    /* subjects reach PAST the type space, which is the point: a station id is about no type */
    ASSERT_TRUE(!iotdata_node_subject_is_type(IOTDATA_NODE_SUBJECT_NODE), "NODE is not a type");
    ASSERT_TRUE(!iotdata_node_subject_is_type(IOTDATA_NODE_SUBJECT_MESH), "MESH is not a type");
    ASSERT_TRUE(iotdata_node_subject_is_type(0x2A), "a PROPRIETARY type is still a subject");

    /* the tables are STATUS keys now, and each declares its entry width as an ordinary keydef */
    ASSERT_EQ(iotdata_node_tlv_key_width(IOTDATA_NODE_TLV_STATUS, IOTDATA_NODE_STATUS_NODE_PEERS_ENTRY), IOTDATA_NODE_STATUS_NODE_PEERS_ENTRY_SIZE, "stations entry width");
    ASSERT_EQ(iotdata_node_tlv_key_width(IOTDATA_NODE_TLV_STATUS, IOTDATA_NODE_STATUS_FILTERS_ENTRY), IOTDATA_NODE_STATUS_FILTERS_ENTRY_SIZE, "filters entry width");
    ASSERT_EQ(iotdata_node_tlv_key_width(IOTDATA_NODE_TLV_STATUS, IOTDATA_NODE_STATUS_MESH_PEERS_ENTRY), IOTDATA_NODE_STATUS_MESH_PEERS_ENTRY_SIZE, "peers entry width");

    /* the entry accessors must round-trip, since a builder and a reader share only this */
    uint8_t row[IOTDATA_NODE_STATUS_NODE_PEERS_ENTRY_SIZE] = { 0 };
    iotdata_node_entry_put_u16(row, 0, 0x05BF);
    iotdata_node_entry_put_u32(row, 7, 0xDEADBEEFu);
    ASSERT_EQ(iotdata_node_entry_get_u16(row, 0), 0x05BF, "u16 round-trips");
    ASSERT_EQ(iotdata_node_entry_get_u32(row, 7), 0xDEADBEEFu, "u32 round-trips");
    ASSERT_EQ(row[0], 0x05, "and is big-endian on the wire");

    /* proprietary space is neither system nor named -- the split is on the type field's top bit,
       which is 0x20 because the field is 6 bits wide (the key field is 8, so its bit is 0x80) */
    ASSERT_TRUE(iotdata_tlv_type_is_system(0x1F), "0x1F is the last system type");
    ASSERT_TRUE(!iotdata_tlv_type_is_system(0x20), "0x20 is proprietary");
    ASSERT_TRUE(iotdata_node_tlv_name(0x20) == NULL, "proprietary type unnamed");
    ASSERT_TRUE(!iotdata_tlv_key_is_system(0x80), "0x80 is a proprietary key");
    ASSERT_TRUE(iotdata_node_tlv_key_name(IOTDATA_NODE_TLV_STATUS, 0x80) == NULL, "proprietary key unnamed");
    ASSERT_TRUE(IOTDATA_NODE_TLV_NONE != IOTDATA_NODE_TLV_RECEIVE, "sentinel is not a valid type");

    /* RECEIVE is a system type with keys, and IS now requestable -- under the old scheme its
       derived key was 0x00, which REBOOT had already taken, so it could not be asked for at all */
    ASSERT_TRUE(iotdata_tlv_type_is_system(IOTDATA_NODE_TLV_RECEIVE), "receive is a system type");
    ASSERT_TRUE(iotdata_node_tlv_name(IOTDATA_NODE_TLV_RECEIVE) != NULL, "receive is named");
    ASSERT_TRUE(iotdata_node_subject_is_type(IOTDATA_NODE_TLV_RECEIVE), "and is a subject like any other");

    /* Every action is a VERB: there is no action that assigns a value, because a write belongs to
       a mutable TYPE. Two subjects may reuse a number precisely because the spaces are separate. */
    ASSERT_EQ(IOTDATA_NODE_ACTION_NODE_REBOOT, IOTDATA_NODE_ACTION_MESH_PEERS_UPDATE, "numbers are per-subject and may collide");
    ASSERT_TRUE(IOTDATA_NODE_ACTION_MESH_PEERS_DUMP < IOTDATA_NODE_ACTION_PROPRIETARY, "system actions are the lower half");

    /* SETTINGS is a reportable, mutable type: the protocol's own values, with the station id the
       one that makes a node commissionable */
    ASSERT_TRUE(iotdata_node_tlv_is_reportable(IOTDATA_NODE_TLV_SETTINGS), "settings can be asked for");
    ASSERT_EQ(iotdata_node_tlv_key_width(IOTDATA_NODE_TLV_SETTINGS, IOTDATA_NODE_SETTINGS_STATION), 2, "a station is a u16");
    /* A REPORT ENTRY IS VARIABLE WIDTH: a subject and as many rules as it carries. A fixed width
       would have to be the maximum, so a subject with one rule would pay for every rule a build
       allows. The rules themselves are fixed, which is what lets a reader walk them without a
       count -- and a NONE rule is one byte rather than seven, because with no trigger to qualify
       the other six say nothing. */
    ASSERT_EQ(iotdata_node_tlv_key_width(IOTDATA_NODE_TLV_SETTINGS, IOTDATA_NODE_SETTINGS_REPORT), IOTDATA_NODE_WIDTH_VARIABLE, "a report entry is variable width");
    ASSERT_EQ(iotdata_node_tlv_key_width(IOTDATA_NODE_TLV_SETTINGS, IOTDATA_NODE_SETTINGS_TOTAL), 1, "and the completeness marker is one byte");
    ASSERT_EQ(IOTDATA_NODE_SETTINGS_RULE_SIZE, 7, "a rule on the WIRE is seven bytes: a trigger and three u16");
    /* and no sentinel anywhere in it: a settings field always holds a value, so there is nothing
       for "unset" to mean and nothing a reader has to fall back to */
#ifdef IOTDATA_NODE_SETTINGS_UNSET
    ASSERT_TRUE(false, "SETTINGS has no unset sentinel: a setting is always a value");
#endif
    PASS();
}

/* The receive window: the unit it is stated in, and the arithmetic a holder does with it.
 *
 * The units are not the same at both ends ON PURPOSE. The wire carries SECONDS, because an
 * operator states a window and nobody states one to the millisecond; the fit test works in
 * MILLISECONDS, because what a holder has is the window remaining on its own clock. Collapsing
 * both to seconds is what this pins down: whole-second airtime is zero for every frame this
 * protocol can carry at any rate above 2048bps, and the test silently becomes "is there a second
 * left" -- which passes for the 850ms frame it was supposed to be measuring. */
static void test_node_receive_window(void) {
    TEST("Node RECEIVE window: seconds on the wire, milliseconds in the arithmetic");

    /* a stated duration round-trips as SECONDS */
    uint8_t kv[8];
    const size_t n = iotdata_node_receive_build(kv, sizeof(kv), 30u, 0u, 0u /* kinds: any */, 0u);
    ASSERT_TRUE(n > 0, "a window builds");
    iotdata_node_receive_t r;
    iotdata_node_receive_decode(kv, n, &r);
    ASSERT_TRUE(r.has_duration && r.duration_s == 30u, "and parses back as the same number of seconds");
    ASSERT_EQ(iotdata_node_receive_window_s(&r), 30u, "which is the window");

    /* unstated is the system default, not "no window": a holder has to size against something */
    ASSERT_EQ(iotdata_node_receive_build(kv, sizeof(kv), 0u, 0u, 0u /* kinds: any */, 0u), 0u, "an unstated set builds an EMPTY payload");
    iotdata_node_receive_decode(kv, 0, &r);
    ASSERT_TRUE(!r.has_duration, "nothing was stated");
    ASSERT_EQ(iotdata_node_receive_window_s(&r), IOTDATA_NODE_RECEIVE_WINDOW_S_DEFAULT, "so the default stands in");

    /* THE AIRTIME IS REAL. 256 bytes at 2400bps is 853ms, which no integer number of seconds can
       hold; against a 1s window the frame plus the margin does not fit, and against 2s it does. */
    ASSERT_TRUE(!iotdata_node_receive_fits_ms(256, 2400, 1000), "a 853ms frame does not fit a 1s window");
    ASSERT_TRUE(iotdata_node_receive_fits_ms(256, 2400, 2000), "and does fit a 2s one");
    ASSERT_TRUE(!iotdata_node_receive_fits_s(256, 2400, 1), "the same answer through the seconds form");
    ASSERT_TRUE(iotdata_node_receive_fits_s(256, 2400, 2), "both ways");

    /* THE MARGIN IS REAL TOO: a frame whose airtime alone would fit is still refused if the margin
       does not, because the uncertainty covered is the delay before it leaves rather than its size */
    ASSERT_TRUE(!iotdata_node_receive_fits_ms(256, 2400, 900), "airtime alone is not the test: 853ms into 900ms is refused");
    ASSERT_TRUE(iotdata_node_receive_fits_ms(256, 2400, 853 + IOTDATA_NODE_RECEIVE_MARGIN_MS), "the margin is what has to fit beside it");

    /* a smaller frame fits a window a larger one does not: the test DISCRIMINATES, which is the
       whole property an integer-second airtime loses */
    ASSERT_TRUE(iotdata_node_receive_fits_ms(32, 2400, 400), "a 32-byte frame fits 400ms");
    ASSERT_TRUE(!iotdata_node_receive_fits_ms(256, 2400, 400), "where a 256-byte one does not");

    /* an unknown rate is not a refusal: a holder that cannot model its own radio assumes it fits */
    ASSERT_TRUE(iotdata_node_receive_fits_ms(256, 0, 1), "rate 0 means assume it fits");
    ASSERT_TRUE(iotdata_node_receive_fits_s(256, 0, 0), "at any window at all");

    /* and the advertised form agrees with the remaining form, since one calls the other */
    iotdata_node_receive_decode(kv, 0, &r);
    ASSERT_TRUE(iotdata_node_receive_fits(&r, 256, 2400), "the 5s default holds a maximum-size frame");
    const size_t n2 = iotdata_node_receive_build(kv, sizeof(kv), 1u, 0u, 0u /* kinds: any */, 0u);
    iotdata_node_receive_decode(kv, n2, &r);
    ASSERT_TRUE(!iotdata_node_receive_fits(&r, 256, 2400), "a 1s advertised window does not");
    PASS();
}

/* KINDS: what the window is FOR, which is the question a TLV-type mask cannot answer (U2).
 *
 * A firmware image and a thumbnail are both CONTENT, so narrowing a window by TLV type cannot say
 * "firmware six-hourly, thumbnails every window" -- and that sentence is the whole system-management
 * value of narrowing one at all. So the mask is over CONTENT's KIND vocabulary, and the two
 * properties worth pinning are the ones a sender depends on: an absent or empty mask accepts
 * ANYTHING, and a stated one costs two bytes rather than a protocol version.
 */
static void test_node_receive_kinds(void) {
    TEST("Node RECEIVE kinds: what the window is for, and silence meaning anything");

    uint8_t kv[16];
    iotdata_node_receive_t r;

    /* FIRMWARE ONLY, which is the ratchet: this window is for the expensive thing and nothing else */
    const size_t n = iotdata_node_receive_build(kv, sizeof(kv), 300u, 0u, IOTDATA_CONTENT_KIND_BIT(IOTDATA_CONTENT_KIND_FIRMWARE), 0u);
    ASSERT_TRUE(n > 0, "a window with a kind mask builds");
    iotdata_node_receive_decode(kv, n, &r);
    ASSERT_TRUE(r.has_kinds && r.kinds == IOTDATA_CONTENT_KIND_BIT(IOTDATA_CONTENT_KIND_FIRMWARE), "and the mask round-trips");
    ASSERT_TRUE(iotdata_node_receive_accepts_kind(&r, IOTDATA_CONTENT_KIND_FIRMWARE), "firmware is accepted");
    ASSERT_TRUE(!iotdata_node_receive_accepts_kind(&r, IOTDATA_CONTENT_KIND_THUMBNAIL), "and a thumbnail is not, in THIS window");
    ASSERT_EQ(iotdata_node_receive_window_s(&r), 300u, "the window beside it is untouched");

    /* TWO KINDS AT ONCE, because it is a mask and not a selector */
    const size_t n2 = iotdata_node_receive_build(kv, sizeof(kv), 0u, 0u, (uint16_t)(IOTDATA_CONTENT_KIND_BIT(IOTDATA_CONTENT_KIND_THUMBNAIL) | IOTDATA_CONTENT_KIND_BIT(IOTDATA_CONTENT_KIND_SNAPSHOT)), 0u);
    iotdata_node_receive_decode(kv, n2, &r);
    ASSERT_TRUE(iotdata_node_receive_accepts_kind(&r, IOTDATA_CONTENT_KIND_THUMBNAIL) && iotdata_node_receive_accepts_kind(&r, IOTDATA_CONTENT_KIND_SNAPSHOT), "both of the two it named");
    ASSERT_TRUE(!iotdata_node_receive_accepts_kind(&r, IOTDATA_CONTENT_KIND_FIRMWARE), "and not the one it did not");

    /* SILENCE IS ANYTHING, which is what every node says until a manager narrows it -- and it is
       why this landed with no behaviour change anywhere: a holder that has heard nothing behaves
       exactly as it did before the mask existed. */
    ASSERT_EQ(iotdata_node_receive_build(kv, sizeof(kv), 0u, 0u, IOTDATA_CONTENT_KINDS_ANY, 0u), 0u, "an ANY mask states nothing and costs no bytes");
    iotdata_node_receive_decode(kv, 0, &r);
    ASSERT_TRUE(!r.has_kinds, "nothing was stated");
    ASSERT_TRUE(iotdata_node_receive_accepts_kind(&r, IOTDATA_CONTENT_KIND_FIRMWARE) && iotdata_node_receive_accepts_kind(&r, IOTDATA_CONTENT_KIND_THUMBNAIL), "so every kind is accepted");

    /* AND A STATED ZERO IS STILL ANYTHING, not "nothing". That is the opposite of the TYPES mask
       beside it, where a stated zero means "I accept no TLV type at all" -- and the difference is
       deliberate: a type mask is a GATE on what may arrive, where a kind mask is a HINT about what
       is worth sending, so the empty hint is no hint rather than a refusal of everything. */
    uint8_t raw[4];
    iotdata_kvr_t b;
    iotdata_kvr_init(&b, raw, sizeof(raw));
    iotdata_kvr_add_u16(&b, IOTDATA_NODE_RECEIVE_KINDS, 0u);
    iotdata_node_receive_decode(raw, b.len, &r);
    ASSERT_TRUE(r.has_kinds && r.kinds == 0u, "a zero mask is on the wire");
    ASSERT_TRUE(iotdata_node_receive_accepts_kind(&r, IOTDATA_CONTENT_KIND_FIRMWARE), "and still accepts everything");

    /* THE VOCABULARY FITS THE FIELD EXACTLY: four bits of kind, sixteen kinds, a u16 of mask. */
    ASSERT_EQ(IOTDATA_CONTENT_KIND_BIT(IOTDATA_CONTENT_KIND_MAX), 0x8000u, "the last kind is the top bit");
    ASSERT_EQ(IOTDATA_CONTENT_KIND_BIT(IOTDATA_CONTENT_KIND_MAX + 1), 0x0001u, "and the one past it wraps rather than overflowing the field");

    PASS();
}

/*
 * TYPES: THE OTHER MASK, AND THE ONE THAT IS A GATE RATHER THAN A HINT.
 *
 * `iotdata_node_receive_accepts()` had NO assertion anywhere until 2026-12-04 while its sibling
 * `accepts_kind()` above had six -- and it is the worse half to leave uncovered, because it sits in
 * a DELIVERY PATH: iotdata_node_down.h:751 refuses to hand a held frame to a station that would not
 * accept its type. doc/node.md findings 29 and 31.
 *
 * IT IS HARMLESS TODAY FOR A REASON THAT IS ITSELF THE FIRST ASSERTION: every producer in the tree
 * passes types = 0, so nothing on the air states a mask, `has_types` is false everywhere and the
 * gate defaults OPEN. That is the cell this group pins -- so the day a node does narrow its types,
 * the predicate deciding every delivery to it is no longer being run for the first time.
 */
static void test_node_receive_types(void) {
    TEST("Node RECEIVE types: the gate in the delivery path, and silence meaning anything");

    uint8_t kv[16];
    iotdata_node_receive_t r;

    /* AN UNSTATED MASK ACCEPTS EVERYTHING -- the state of every node in the fleet, and the reason
       down.h's gate has never refused anything. Asserted against the type that gate actually asks
       about, so this is the live case and not a representative one. */
    const size_t n = iotdata_node_receive_build(kv, sizeof(kv), 300u, 0u, IOTDATA_CONTENT_KINDS_ANY, 0u);
    ASSERT_TRUE(n > 0, "a window with no type mask builds");
    iotdata_node_receive_decode(kv, n, &r);
    ASSERT_TRUE(!r.has_types, "and states no types");
    ASSERT_TRUE(iotdata_node_receive_accepts(&r, IOTDATA_NODE_TLV_REQUEST), "so a REQUEST is accepted -- the type the hold table asks about");
    ASSERT_TRUE(iotdata_node_receive_accepts(&r, IOTDATA_NODE_TLV_CONTENT), "and so is CONTENT, and everything else");

    /* A STATED MASK IS A GATE: what it names is in and what it does not is out */
    const uint16_t mask = (uint16_t)((1u << IOTDATA_NODE_TLV_REQUEST) | (1u << IOTDATA_NODE_TLV_CONTROL));
    const size_t n2 = iotdata_node_receive_build(kv, sizeof(kv), 0u, mask, IOTDATA_CONTENT_KINDS_ANY, 0u);
    iotdata_node_receive_decode(kv, n2, &r);
    ASSERT_TRUE(r.has_types && r.types == mask, "the mask round-trips");
    ASSERT_TRUE(iotdata_node_receive_accepts(&r, IOTDATA_NODE_TLV_REQUEST) && iotdata_node_receive_accepts(&r, IOTDATA_NODE_TLV_CONTROL), "both named types are accepted");
    ASSERT_TRUE(!iotdata_node_receive_accepts(&r, IOTDATA_NODE_TLV_CONTENT), "and one it did not name is refused -- a held CONTENT offer would not be delivered");

    /* A STATED ZERO REFUSES EVERYTHING, which is the deliberate opposite of the KIND mask beside it
       (see that group's last paragraph: a type mask is a gate, a kind mask is a hint). It cannot be
       produced by receive_build -- `if (types != 0)` omits it -- so it is written on the wire by
       hand here, because a reader has to survive it whether or not our builder can make one. */
    uint8_t raw[4];
    iotdata_kvr_t b;
    iotdata_kvr_init(&b, raw, sizeof(raw));
    iotdata_kvr_add_u16(&b, IOTDATA_NODE_RECEIVE_TYPES, 0u);
    iotdata_node_receive_decode(raw, b.len, &r);
    ASSERT_TRUE(r.has_types && r.types == 0u, "a zero mask is on the wire");
    ASSERT_TRUE(!iotdata_node_receive_accepts(&r, IOTDATA_NODE_TLV_REQUEST), "and it accepts nothing at all");

    /* THE BOUNDARY, which is where a shift would otherwise alias: the mask is 16 bits and the
       system type space runs to 0x1F, so a type above the field's width must be refused rather
       than wrapping into a bit that happens to be set. Bit 1 is set below, and type 17 (0x11)
       would read it if the shift were taken modulo 16. */
    iotdata_kvr_init(&b, raw, sizeof(raw));
    iotdata_kvr_add_u16(&b, IOTDATA_NODE_RECEIVE_TYPES, 0x0002u);
    iotdata_node_receive_decode(raw, b.len, &r);
    ASSERT_TRUE(iotdata_node_receive_accepts(&r, 1u), "the bit that is set is accepted");
    ASSERT_TRUE(!iotdata_node_receive_accepts(&r, 17u), "and a type 16 above it is not -- no aliasing");
    ASSERT_TRUE(!iotdata_node_receive_accepts(&r, IOTDATA_TLV_TYPE_SYSTEM_MAX), "nor the last system type");
    ASSERT_TRUE(!iotdata_node_receive_accepts(&r, IOTDATA_TLV_TYPE_SYSTEM_MAX + 1), "nor one past the system space, which is nobody's to narrow");

    PASS();
}

/* DELAY: the window is not always NOW, and an absent key says that it is.
 *
 * The key exists for a node that transmits once or twice a day and listens in the evening: it
 * piggybacks the countdown onto a reading it was sending anyway, rather than waking at the chosen
 * hour to send a bare RECEIVE for no other reason. Two properties are worth holding down -- a zero
 * delay costs NOTHING on the air, and an over-cap delay is CLAMPED rather than dropped, because a
 * dropped one reads as "now", which is the only reading that puts a frame into a sleeping node. */
static void test_node_receive_delay(void) {
    TEST("Node RECEIVE delay: absent means now, and the cap holds at both ends");

    uint8_t kv[16];
    iotdata_node_receive_t r;

    const size_t n = iotdata_node_receive_build(kv, sizeof(kv), 30u, 0u, 0u /* kinds: any */, 3600u);
    ASSERT_TRUE(n > 0, "a delayed window builds");
    iotdata_node_receive_decode(kv, n, &r);
    ASSERT_TRUE(r.has_delay && r.delay_s == 3600u, "an hour's delay round-trips as seconds");
    ASSERT_EQ(iotdata_node_receive_delay_s(&r), 3600u, "which is the countdown");
    ASSERT_EQ(iotdata_node_receive_window_s(&r), 30u, "and the window beside it is untouched");

    /* zero is the ordinary case, and it has nothing to say */
    uint8_t kv0[16];
    const size_t n0 = iotdata_node_receive_build(kv0, sizeof(kv0), 30u, 0u, 0u /* kinds: any */, 0u);
    ASSERT_TRUE(n0 < n && memcmp(kv0, kv, n0) == 0, "a zero delay adds NOTHING to the payload");
    iotdata_node_receive_decode(kv0, n0, &r);
    ASSERT_TRUE(!r.has_delay, "so nothing was stated");
    ASSERT_EQ(iotdata_node_receive_delay_s(&r), 0u, "and an unstated delay reads as now");

    /* the cap on the way out: a node cannot state what it cannot mean */
    const size_t nc = iotdata_node_receive_build(kv, sizeof(kv), 30u, 0u, 0u /* kinds: any */, IOTDATA_NODE_RECEIVE_DELAY_S_MAX + 1000u);
    iotdata_node_receive_decode(kv, nc, &r);
    ASSERT_EQ(iotdata_node_receive_delay_s(&r), IOTDATA_NODE_RECEIVE_DELAY_S_MAX, "an over-cap delay is capped where it is built");

    /* and on the way in, where the number came from somebody else's encoder */
    {
        uint8_t rawbuf[16];
        iotdata_kvr_t raw;
        iotdata_kvr_init(&raw, rawbuf, sizeof(rawbuf));
        iotdata_kvr_add_u32(&raw, IOTDATA_NODE_RECEIVE_DELAY_S, 7u * 24u * 60u * 60u);
        iotdata_node_receive_decode(rawbuf, raw.len, &r);
        ASSERT_TRUE(r.has_delay, "a week arriving on the air is CLAMPED");
        ASSERT_EQ(iotdata_node_receive_delay_s(&r), IOTDATA_NODE_RECEIVE_DELAY_S_MAX, "and not discarded, because discarding it would read as NOW");
    }
    PASS();
}

static void test_node_status_tlv(void) {
    TEST("Node STATUS TLV encode/decode via kvr");
    begin(0, 1, 48);

    uint8_t kvbuf[64];
    iotdata_kvr_t kv;
    iotdata_kvr_init(&kv, kvbuf, sizeof(kvbuf));
    iotdata_kvr_add_u32(&kv, IOTDATA_NODE_STATUS_UPTIME_S, 3600);
    iotdata_kvr_add_u16(&kv, IOTDATA_NODE_STATUS_RESTARTS, 7);
    iotdata_kvr_add_u8(&kv, IOTDATA_NODE_STATUS_REASON, IOTDATA_NODE_REASON_WATCHDOG);
    iotdata_kvr_add_i8(&kv, IOTDATA_NODE_STATUS_TEMPERATURE_C, -5);
    ASSERT_TRUE(!kv.overflow, "built");
    ASSERT_OK(iotdata_encode_tlv(&enc, IOTDATA_NODE_TLV_STATUS, kvbuf, (uint8_t)kv.len), "encode");
    finish();
    decode_pkt();

    ASSERT_EQ(dec.tlv_count, 1, "one tlv");
    ASSERT_EQ(dec.tlv[0].type, IOTDATA_NODE_TLV_STATUS, "type");

    size_t cur = 0;
    uint8_t k, n;
    const uint8_t *v;
    int seen = 0;
    while (iotdata_kvr_next(dec.tlv[0].raw, dec.tlv[0].length, &cur, &k, &v, &n)) {
        /* every key is known, and arrived at the width its definition claims */
        ASSERT_TRUE(iotdata_node_tlv_key_name(IOTDATA_NODE_TLV_STATUS, k) != NULL, "key named");
        ASSERT_EQ(n, iotdata_node_tlv_key_width(IOTDATA_NODE_TLV_STATUS, k), "width matches definition");
        switch (k) {
        case IOTDATA_NODE_STATUS_UPTIME_S:
            ASSERT_TRUE(iotdata_kvr_u32(v, n, 0) == 3600u, "uptime");
            break;
        case IOTDATA_NODE_STATUS_RESTARTS:
            ASSERT_EQ(iotdata_kvr_u16(v, n, 0), 7, "restarts");
            break;
        case IOTDATA_NODE_STATUS_REASON:
            ASSERT_EQ(strcmp(iotdata_node_tlv_status_reason_str(iotdata_kvr_u8(v, n, 0)), "watchdog"), 0, "reason");
            break;
        case IOTDATA_NODE_STATUS_TEMPERATURE_C:
            ASSERT_EQ(iotdata_kvr_i8(v, n, 0), -5, "temperature is signed");
            break;
        default:
            break;
        }
        seen++;
    }
    ASSERT_EQ(seen, 4, "all four keys walked");
    PASS();
}

/* An empty RECEIVE is the whole message "listening, for anything" -- and because its type is 0x00
   and its length 0, every bit of it is zero. Worth pinning that this survives a round trip, since
   it is the one system TLV indistinguishable from a run of zero bits. */
static void test_node_receive_tlv(void) {
    TEST("Node RECEIVE TLV, empty and populated");

    begin(0, 1, 49);
    ASSERT_OK(iotdata_encode_tlv(&enc, IOTDATA_NODE_TLV_RECEIVE, NULL, 0), "encode empty");
    finish();
    decode_pkt();
    ASSERT_EQ(dec.tlv_count, 1, "one tlv");
    ASSERT_EQ(dec.tlv[0].type, IOTDATA_NODE_TLV_RECEIVE, "type 0x00 survives");
    ASSERT_EQ(dec.tlv[0].length, 0, "zero length");
    ASSERT_EQ(dec.tlv[0].format, IOTDATA_TLV_FMT_RAW, "raw");
    size_t cur = 0;
    uint8_t k, n;
    const uint8_t *v;
    ASSERT_TRUE(!iotdata_kvr_next(dec.tlv[0].raw, dec.tlv[0].length, &cur, &k, &v, &n), "no keys to walk");

    /* the same type carrying both its optional keys */
    begin(0, 1, 50);
    uint8_t kvbuf[32];
    iotdata_kvr_t kv;
    iotdata_kvr_init(&kv, kvbuf, sizeof(kvbuf));
    iotdata_kvr_add_u16(&kv, IOTDATA_NODE_RECEIVE_DURATION_S, 500);
    /* u16, not u32: the field was documented over a 64-type space it could only address half of,
       and is now the SYSTEM set, which 16 bits cover with room to spare. */
    iotdata_kvr_add_u16(&kv, IOTDATA_NODE_RECEIVE_TYPES, (uint16_t)((1u << IOTDATA_NODE_TLV_CONTROL) | (1u << IOTDATA_NODE_TLV_CONFIG)));
    ASSERT_TRUE(!kv.overflow, "built");
    ASSERT_OK(iotdata_encode_tlv(&enc, IOTDATA_NODE_TLV_RECEIVE, kvbuf, (uint8_t)kv.len), "encode");
    finish();
    decode_pkt();

    ASSERT_EQ(dec.tlv[0].type, IOTDATA_NODE_TLV_RECEIVE, "type");
    cur = 0;
    int seen = 0;
    uint16_t types = 0;
    while (iotdata_kvr_next(dec.tlv[0].raw, dec.tlv[0].length, &cur, &k, &v, &n)) {
        ASSERT_TRUE(iotdata_node_tlv_key_name(IOTDATA_NODE_TLV_RECEIVE, k) != NULL, "key named");
        ASSERT_EQ(n, iotdata_node_tlv_key_width(IOTDATA_NODE_TLV_RECEIVE, k), "width matches definition");
        if (k == IOTDATA_NODE_RECEIVE_DURATION_S)
            ASSERT_EQ(iotdata_kvr_u16(v, n, 0), 500, "duration");
        if (k == IOTDATA_NODE_RECEIVE_TYPES)
            types = iotdata_kvr_u16(v, n, 0);
        seen++;
    }
    ASSERT_EQ(seen, 2, "both keys walked");
    ASSERT_TRUE((types & (uint16_t)(1u << IOTDATA_NODE_TLV_CONFIG)) != 0, "config accepted");
    ASSERT_TRUE((types & (uint16_t)(1u << IOTDATA_NODE_TLV_CONTENT)) == 0, "content declined");
    PASS();
}

/* DIAGNOSTICS SYNC (I.88, stage 2c; ONE NUMBER since stage 4e) is packed positional like a manifest, and for the same
   reason: a node encodes it and a gateway decodes it, so only a test of the bytes keeps the two honest. */
static void test_node_diagnostics_sync(void) {
    TEST("Node DIAGNOSTICS SYNC, the real time at uptime 0");

    uint8_t buf[32];
    const iotdata_node_diagnostics_sync_t put = { .epoch_ms = 0x0000019B2E3F4A5Bull };
    ASSERT_EQ_U(iotdata_node_diagnostics_sync_encode(buf, sizeof(buf), &put), IOTDATA_NODE_DIAGNOSTICS_SYNC_SIZE, "eight bytes from a node that knows the real time");
    ASSERT_TRUE(buf[0] == 0x00u && buf[2] == 0x01u && buf[7] == 0x5Bu, "all eight of the real time, big-endian");
    iotdata_node_diagnostics_sync_t got = { 0 };
    ASSERT_TRUE(iotdata_node_diagnostics_sync_decode(buf, IOTDATA_NODE_DIAGNOSTICS_SYNC_SIZE, &got) && got.epoch_ms == put.epoch_ms, "and it reads back to the last bit");

    /* NO REAL TIME IS A SYNC OF 0, all eight bytes of it (stage 4g; it was no SYNC at all, which a reader could not tell
       from a lost one): the node saying it does not know */
    const iotdata_node_diagnostics_sync_t none = { .epoch_ms = 0u };
    memset(buf, 0xEE, sizeof(buf));
    ASSERT_EQ_U(iotdata_node_diagnostics_sync_encode(buf, sizeof(buf), &none), IOTDATA_NODE_DIAGNOSTICS_SYNC_SIZE, "eight bytes from a node that does not know the real time too");
    ASSERT_TRUE(buf[0] == 0x00u && buf[3] == 0x00u && buf[7] == 0x00u && buf[IOTDATA_NODE_DIAGNOSTICS_SYNC_SIZE] == 0xEEu, "every one of them 0, and not a byte past them");
    got.epoch_ms = 1u;
    ASSERT_TRUE(iotdata_node_diagnostics_sync_decode(buf, IOTDATA_NODE_DIAGNOSTICS_SYNC_SIZE, &got) && got.epoch_ms == 0u, "and it reads back as 0: not known");

    /* A LONGER VALUE IS READ FOR WHAT IS HERE: a field added later goes at the end, and an older reader passes it by */
    (void)iotdata_node_diagnostics_sync_encode(buf, sizeof(buf), &put);
    memset(&buf[IOTDATA_NODE_DIAGNOSTICS_SYNC_SIZE], 0xEE, 4u);
    got.epoch_ms = 0u;
    ASSERT_TRUE(iotdata_node_diagnostics_sync_decode(buf, IOTDATA_NODE_DIAGNOSTICS_SYNC_SIZE + 4u, &got) && got.epoch_ms == put.epoch_ms, "a longer value reads the same");
    ASSERT_TRUE(!iotdata_node_diagnostics_sync_decode(buf, IOTDATA_NODE_DIAGNOSTICS_SYNC_SIZE - 1u, &got), "seven bytes are not a SYNC");
    ASSERT_EQ_U(iotdata_node_diagnostics_sync_encode(buf, IOTDATA_NODE_DIAGNOSTICS_SYNC_SIZE - 1u, &put), 0u, "and one that does not fit is not written short");
    const char *const name = iotdata_node_tlv_key_name(IOTDATA_NODE_TLV_DIAGNOSTICS, IOTDATA_NODE_DIAGNOSTICS_SYNC);
    ASSERT_TRUE(name != NULL && strcmp(name, "sync") == 0, "and its name is sync");
    PASS();
}

/* FETCH AND DUMP'S SPAN (I.88, stage 3a; stage 4f): where to start, and how many at most, each optional. The sign of `from` is
   the whole question -- a number, or so many before the next -- so it is pinned at both ends of the range; and what is left
   out is the node's DATA_DEFAULT, which the two resolvers are handed. */
static void test_node_diagnostics_fetch(void) {
    TEST("Node DIAGNOSTICS FETCH and DUMP's span, packed positional");

    uint8_t buf[16];
    const iotdata_node_diagnostics_span_t put = { .parts = 2u, .from = 0x01020304, .many = 0x0A0Bu };
    ASSERT_EQ_U(iotdata_node_diagnostics_span_encode(buf, sizeof(buf), &put), IOTDATA_NODE_DIAGNOSTICS_SPAN_SIZE, "from and many: six bytes");
    ASSERT_TRUE(buf[0] == 0x01u && buf[3] == 0x04u && buf[4] == 0x0Au && buf[5] == 0x0Bu, "from, then many, both big-endian");
    iotdata_node_diagnostics_span_t got;
    ASSERT_TRUE(iotdata_node_diagnostics_span_decode(buf, IOTDATA_NODE_DIAGNOSTICS_SPAN_SIZE, &got) && got.parts == 2u && got.from == put.from && got.many == put.many, "and they read back");

    /* A NEGATIVE FROM IS ITS TWO'S COMPLEMENT ON THE WIRE, and comes back negative at both ends of the range */
    const int32_t froms[] = { -1, -20, -2147483647 - 1, 2147483647, 0 };
    for (size_t i = 0; i < sizeof(froms) / sizeof(froms[0]); i++) {
        const iotdata_node_diagnostics_span_t f = { .parts = 2u, .from = froms[i], .many = 1u };
        (void)iotdata_node_diagnostics_span_encode(buf, sizeof(buf), &f);
        ASSERT_TRUE(iotdata_node_diagnostics_span_decode(buf, IOTDATA_NODE_DIAGNOSTICS_SPAN_SIZE, &got) && got.from == froms[i], "a from of either sign reads back as itself");
    }
    const iotdata_node_diagnostics_span_t last = { .parts = 2u, .from = -20, .many = 20u };
    (void)iotdata_node_diagnostics_span_encode(buf, sizeof(buf), &last);
    ASSERT_TRUE(buf[0] == 0xFFu && buf[1] == 0xFFu && buf[2] == 0xFFu && buf[3] == 0xECu, "-20 is FF FF FF EC");

    /* A LONGER VALUE IS READ FOR WHAT IS HERE; FIVE BYTES ARE A FROM; ONE TO THREE ARE NOTHING */
    memset(&buf[IOTDATA_NODE_DIAGNOSTICS_SPAN_SIZE], 0xEE, 4u);
    ASSERT_TRUE(iotdata_node_diagnostics_span_decode(buf, IOTDATA_NODE_DIAGNOSTICS_SPAN_SIZE + 4u, &got) && got.parts == 2u && got.from == -20 && got.many == 20u, "a longer value is read for what is here");
    ASSERT_TRUE(iotdata_node_diagnostics_span_decode(buf, 5u, &got) && got.parts == 1u && got.from == -20, "five bytes are a from, and a byte too few for a many");
    ASSERT_TRUE(!iotdata_node_diagnostics_span_decode(buf, 3u, &got) && !iotdata_node_diagnostics_span_decode(buf, 1u, &got), "one to three bytes are no from, and refused");
    ASSERT_EQ_U(iotdata_node_diagnostics_span_encode(buf, IOTDATA_NODE_DIAGNOSTICS_SPAN_SIZE - 1u, &put), 0u, "and one that does not fit is not written short");

    /* EACH OPTIONAL (stage 4f): from alone is four bytes, nothing is nothing, and a many of 0 is a many like any other on the wire */
    const iotdata_node_diagnostics_span_t from_alone = { .parts = 1u, .from = -20, .many = 99u }, none = { .parts = 0u, .from = 5, .many = 5u };
    ASSERT_EQ_U(iotdata_node_diagnostics_span_encode(buf, sizeof(buf), &from_alone), 4u, "from alone: four bytes, and the many left out");
    ASSERT_TRUE(iotdata_node_diagnostics_span_decode(buf, 4u, &got) && got.parts == 1u && got.from == -20 && got.many == 0u, "and it reads back as from alone");
    ASSERT_EQ_U(iotdata_node_diagnostics_span_encode(buf, sizeof(buf), &none), 0u, "nothing given is nothing written");
    ASSERT_TRUE(iotdata_node_diagnostics_span_decode(NULL, 0u, &got) && got.parts == 0u, "and nothing reads as nothing given");
    const iotdata_node_diagnostics_span_t every = { .parts = 2u, .from = 0, .many = 0u };
    (void)iotdata_node_diagnostics_span_encode(buf, sizeof(buf), &every);
    ASSERT_TRUE(iotdata_node_diagnostics_span_decode(buf, 6u, &got) && got.parts == 2u && got.many == 0u, "a many of 0 reads back: it is every record, and no longer refused");

    /* WHERE IT STARTS: a number as it is, counted back from the next, or -- with no from -- the MARK (stage 4f) */
    const uint16_t dflt = 8u;
#define START_AT(from_, next_) iotdata_node_diagnostics_span_start(&(const iotdata_node_diagnostics_span_t){ .parts = 1u, .from = (from_) }, (next_), 1000u, dflt)
    ASSERT_EQ_U(START_AT(1123, 500u), 1123u, "a number is where it starts, even past the next");
    ASSERT_EQ_U(START_AT(0, 500u), 0u, "and 0 is before every record");
    ASSERT_EQ_U(START_AT(-20, 1123u), 1103u, "-20 is twenty numbers before the next");
    ASSERT_EQ_U(START_AT(-1, 1123u), 1122u, "-1 is the newest alone");
    ASSERT_EQ_U(START_AT(-20, 20u), 0u, "as far back as there are numbers is from the oldest");
    ASSERT_EQ_U(START_AT(-20, 7u), 0u, "and further back is too");
    ASSERT_EQ_U(START_AT(-2147483647 - 1, 4294967295u), 2147483647u, "INT32_MIN is counted without overflowing");
#undef START_AT
    ASSERT_EQ_U(iotdata_node_diagnostics_span_start(&none, 1123u, 1100u, dflt), 1100u, "no from is the MARK, whatever `from` holds: what is new since the last scheduled report");
    ASSERT_EQ_U(iotdata_node_diagnostics_span_start(&none, 1123u, 1123u, dflt), 1123u, "a mark at the next number is nothing new, and starts there");
    ASSERT_EQ_U(iotdata_node_diagnostics_span_start(&none, 1123u, 0u, dflt), 1115u, "a mark that is lost is the newest DATA_DEFAULT, as a scheduled report's is");
    ASSERT_EQ_U(iotdata_node_diagnostics_span_start(&none, 1123u, 1124u, dflt), 1115u, "and so is one past the next number, which nothing could reach");
    ASSERT_EQ_U(iotdata_node_diagnostics_span_start(&none, 5u, 0u, dflt), 0u, "and from the oldest where there are fewer numbers than that");
    ASSERT_EQ_U(iotdata_node_diagnostics_span_start(&from_alone, 1123u, 1100u, dflt), 1103u, "a from said is the from -- -20, twenty before the next -- whatever the mark");
    /* AND HOW MANY: DATA_DEFAULT where no many is said, every record for a many of 0, and the many otherwise */
    ASSERT_EQ_U(iotdata_node_diagnostics_span_many(&none, dflt), 8u, "no many, nothing at all: DATA_DEFAULT");
    ASSERT_EQ_U(iotdata_node_diagnostics_span_many(&from_alone, dflt), 8u, "no many after a from: DATA_DEFAULT, whatever `many` holds");
    ASSERT_EQ_U(iotdata_node_diagnostics_span_many(&last, dflt), 20u, "a many is what is sent");
    ASSERT_EQ_U(iotdata_node_diagnostics_span_many(&every, dflt), UINT32_MAX, "and a many of 0 is every record there is");

    const char *const name = iotdata_node_tlv_key_name(IOTDATA_NODE_TLV_DIAGNOSTICS, IOTDATA_NODE_DIAGNOSTICS_FETCH);
    ASSERT_TRUE(name != NULL && strcmp(name, "fetch") == 0, "and its name is fetch");
    ASSERT_EQ_U(iotdata_node_diagnostics_key_kind(IOTDATA_NODE_DIAGNOSTICS_FETCH), IOTDATA_NODE_DIAGNOSTICS_KIND_CONTROL, "and it is a control");

    /* AND TRACE (stage 4d): a control too, of two bytes -- the seconds */
    const char *const traced = iotdata_node_tlv_key_name(IOTDATA_NODE_TLV_DIAGNOSTICS, IOTDATA_NODE_DIAGNOSTICS_TRACE);
    ASSERT_TRUE(traced != NULL && strcmp(traced, "trace") == 0, "trace's name is trace");
    ASSERT_EQ_U(iotdata_node_diagnostics_key_kind(IOTDATA_NODE_DIAGNOSTICS_TRACE), IOTDATA_NODE_DIAGNOSTICS_KIND_CONTROL, "and it is a control");
    ASSERT_EQ_U(iotdata_node_tlv_key_width(IOTDATA_NODE_TLV_DIAGNOSTICS, IOTDATA_NODE_DIAGNOSTICS_TRACE), 2u, "of two bytes, the seconds");
    PASS();
}

/* CLEAR CARRIES ITS NUMBER (stage 4c): an optional `until`. Empty is every record, which is what the bare word always sent --
   so the codec writes nothing for it. DUMP's span is FETCH's since stage 4f, and is tested there. */
static void test_node_diagnostics_clear_dump(void) {
    TEST("node: diagnostics CLEAR until (I.88, stage 4c)");
    uint8_t buf[8];
    iotdata_node_diagnostics_clear_t c = { .all = false, .until = 0x01020304u }, cg;
    ASSERT_EQ_U(iotdata_node_diagnostics_clear_encode(buf, sizeof(buf), &c), IOTDATA_NODE_DIAGNOSTICS_CLEAR_SIZE, "CLEAR until: four bytes");
    ASSERT_TRUE(buf[0] == 0x01 && buf[3] == 0x04, "big-endian, as every number here");
    ASSERT_TRUE(iotdata_node_diagnostics_clear_decode(buf, 4u, &cg) && !cg.all && cg.until == 0x01020304u, "and it reads back");
    ASSERT_TRUE(iotdata_node_diagnostics_clear_decode(buf, 6u, &cg) && cg.until == 0x01020304u, "a longer value for its first four");
    const iotdata_node_diagnostics_clear_t all = { .all = true, .until = 7u };
    ASSERT_EQ_U(iotdata_node_diagnostics_clear_encode(buf, sizeof(buf), &all), 0u, "all of them is nothing written, as the bare word always was");
    ASSERT_TRUE(iotdata_node_diagnostics_clear_decode(NULL, 0u, &cg) && cg.all && cg.until == 0u, "and nothing reads as all of them");
    ASSERT_TRUE(!iotdata_node_diagnostics_clear_decode(buf, 1u, &cg) && !iotdata_node_diagnostics_clear_decode(buf, 3u, &cg), "one to three bytes are no number, and refused");
    ASSERT_EQ_U(iotdata_node_diagnostics_clear_encode(buf, 3u, &c), 0u, "and one that does not fit is not written short");

    PASS();
}

/* THE NUMBER A RECORD CARRIES (stage 3b), which a node reads off each record it reports to know how far its
   scheduled reports have got: read over a length, so a DATA value that is no string is read as safely as one. */
static void test_node_diagnostics_record_number(void) {
    TEST("Node DIAGNOSTICS record number, DATA_DEFAULT and DETAIL");

    uint32_t n = 0;
    const char *const nd = "ND,1695:8052633,6,4,0,,184,";
    ASSERT_TRUE(iotdata_node_diagnostics_record_number(nd, strlen(nd), &n) && n == 1695u, "the digits between the comma and the colon");
    const char *const big = "FRX,4294967295:1,0x001";
    ASSERT_TRUE(iotdata_node_diagnostics_record_number(big, strlen(big), &n) && n == 4294967295u, "the largest number there is");
    const char *const huge = "FRX,4294967296:1,0x001";
    ASSERT_TRUE(!iotdata_node_diagnostics_record_number(huge, strlen(huge), &n), "and one past it is not a number");
    const char *const old = "FRX,1766300000123,0x001,13889";
    ASSERT_TRUE(!iotdata_node_diagnostics_record_number(old, strlen(old), &n), "a stamp with no colon carries no number");
    const char *const none[] = { "", "ND", "ND,", "ND,:5", "ND,x1:5", "ND,12" };
    for (size_t i = 0; i < sizeof(none) / sizeof(none[0]); i++)
        ASSERT_TRUE(!iotdata_node_diagnostics_record_number(none[i], strlen(none[i]), &n), "and neither does a line cut short or malformed");
    /* OVER ITS LENGTH AND NOT TO A NUL: the colon past the length is not read */
    ASSERT_TRUE(!iotdata_node_diagnostics_record_number(nd, 7u, &n), "a value that ends before the colon has no number");
    ASSERT_TRUE(iotdata_node_diagnostics_record_number(nd, 8u, &n) && n == 1695u, "and one that ends at it has");
    ASSERT_TRUE(!iotdata_node_diagnostics_record_number(NULL, 4u, &n) && !iotdata_node_diagnostics_record_number(nd, strlen(nd), NULL), "and nothing is read from or into nothing");

    const char *const name = iotdata_node_tlv_key_name(IOTDATA_NODE_TLV_DIAGNOSTICS, IOTDATA_NODE_DIAGNOSTICS_DATA_DEFAULT);
    ASSERT_TRUE(name != NULL && strcmp(name, "data-default") == 0, "data-default is the setting's name");
    ASSERT_TRUE(iotdata_node_tlv_key_from_name(IOTDATA_NODE_TLV_DIAGNOSTICS, "report-max") < 0, "and report-max, its name until stage 4f, names nothing");
    ASSERT_EQ_U(iotdata_node_tlv_key_width(IOTDATA_NODE_TLV_DIAGNOSTICS, IOTDATA_NODE_DIAGNOSTICS_DATA_DEFAULT), 2u, "two bytes wide");
    ASSERT_EQ_U(iotdata_node_diagnostics_key_kind(IOTDATA_NODE_DIAGNOSTICS_DATA_DEFAULT), IOTDATA_NODE_DIAGNOSTICS_KIND_CONFIG, "and a setting");
    const char *const detail = iotdata_node_tlv_key_name(IOTDATA_NODE_TLV_DIAGNOSTICS, IOTDATA_NODE_DIAGNOSTICS_DETAIL);
    ASSERT_TRUE(detail != NULL && strcmp(detail, "detail") == 0, "detail is the next setting's name");
    ASSERT_EQ_U(iotdata_node_tlv_key_width(IOTDATA_NODE_TLV_DIAGNOSTICS, IOTDATA_NODE_DIAGNOSTICS_DETAIL), 2u, "two bytes wide too");
    ASSERT_EQ_U(iotdata_node_diagnostics_key_kind(IOTDATA_NODE_DIAGNOSTICS_DETAIL), IOTDATA_NODE_DIAGNOSTICS_KIND_CONFIG, "and a setting too");
    ASSERT_EQ_U(IOTDATA_NODE_DIAGNOSTICS_DETAIL_ALL, IOTDATA_NODE_DIAGNOSTICS_DETAIL_FRAMES_TX | IOTDATA_NODE_DIAGNOSTICS_DETAIL_PAGES | IOTDATA_NODE_DIAGNOSTICS_DETAIL_FRAMES_RX,
                "whose bits are frames sent, pages and frames heard, and no others");
    ASSERT_EQ_U(IOTDATA_NODE_DIAGNOSTICS_DETAIL_FRAMES_TX, 0x0001u, "frames sent the bit FRAMES had, so a DETAIL kept before I.90 means what it did of them");
    PASS();
}

/* CONTENT is the one system TLV that is not a kvr: packed positional behind a 32-bit header. These
   pin the MANIFEST shape, because a manifest is the only thing in the protocol whose encoder lives
   off the device (an advertiser builds one from an operator's words) and whose decoder lives on it,
   so the two can only be kept honest by a test of the bytes themselves. */
static void test_node_content_manifest(void) {
    TEST("Node CONTENT MANIFEST, packed positional");

    uint8_t buf[128];
    const iotdata_content_manifest_t put = {
        .id = 0x001003u,
        .generation = 5u,
        .size = 448u,
        .hash = 0x5B5EB8C2E54AA1C4ull,
        .sig_id = 0x001004u,
        .expiry_m = 1440u,
        .encoding = IOTDATA_CONTENT_ENCODING(IOTDATA_CONTENT_TYPE_BINARY, IOTDATA_CONTENT_COMPRESS_NONE),
        .name = "sensor-esp32c3-0.9.11",
    };
    const size_t n = iotdata_content_manifest_encode(buf, sizeof(buf), &put);
    ASSERT_EQ_U(n, IOTDATA_CONTENT_MANIFEST_SIZE + strlen(put.name), "22 bytes plus the name");

    /* The header, read by a decoder that does not yet know what it is looking at. */
    uint8_t kind = 0xFF, tag = 0xFF;
    uint32_t id = 0;
    ASSERT_TRUE(iotdata_content_header_decode(buf, n, &kind, &tag, &id), "the header parses");
    ASSERT_EQ(kind, IOTDATA_CONTENT_MANIFEST, "sub-kind in the high nibble");
    ASSERT_EQ(tag, 5, "the tag in the low one: here a generation");
    ASSERT_EQ_U(id, 0x001003u, "and the content-id in three bytes");
    ASSERT_TRUE(iotdata_content_header_decode(buf, n, NULL, NULL, NULL), "every out may be NULL");

    iotdata_content_manifest_t got;
    ASSERT_TRUE(iotdata_content_manifest_decode(buf, n, &got), "and the manifest parses");
    ASSERT_EQ_U(got.id, put.id, "id");
    ASSERT_EQ(got.generation, put.generation, "generation");
    ASSERT_EQ_U(got.size, put.size, "size");
    ASSERT_TRUE(got.hash == put.hash, "the whole 64-bit hash, byte order included");
    ASSERT_EQ_U(got.sig_id, put.sig_id, "sig-id");
    ASSERT_EQ(got.expiry_m, put.expiry_m, "expiry minutes");
    ASSERT_EQ(got.encoding, put.encoding, "encoding");
    ASSERT_TRUE(got.name != NULL && strcmp(got.name, put.name) == 0, "and the name");
    /* The name is handed out IN PLACE, which is the reason it is NUL-terminated on the wire. */
    ASSERT_TRUE((const uint8_t *)got.name == &buf[21], "the name points into the value, uncopied");

    /* A LONE NUL IS NO NAME, and that is the whole of the optionality -- there is no flag and no
       length to say "absent", so the smallest legal manifest is exactly 22 bytes. */
    const iotdata_content_manifest_t bare = { .id = 0x68E001u, .size = 32u, .sig_id = 0x68E002u, .expiry_m = IOTDATA_CONTENT_EXPIRY_INDEFINITE };
    const size_t bn = iotdata_content_manifest_encode(buf, sizeof(buf), &bare);
    ASSERT_EQ_U(bn, IOTDATA_CONTENT_MANIFEST_SIZE, "22 bytes with no name");
    ASSERT_TRUE(iotdata_content_manifest_decode(buf, bn, &got) && got.name[0] == '\0', "and it reads back as no name");
    ASSERT_EQ(got.expiry_m, IOTDATA_CONTENT_EXPIRY_INDEFINITE, "indefinite is all-ones, as the broadcast id is");
    /* A NULL name is the same statement as an empty one: a caller with nothing to say need not
       reach for a literal to say it with. */
    const iotdata_content_manifest_t nullname = { .id = 0x68E001u, .size = 32u, .name = NULL };
    ASSERT_EQ_U(iotdata_content_manifest_encode(buf, sizeof(buf), &nullname), IOTDATA_CONTENT_MANIFEST_SIZE, "NULL packs as no name");

    /* A SIGNATURE STREAM'S OWN MANIFEST names no stream, because hashing the hashes would recurse
       without end. It needs no flag: §4 makes 0x000xxx unassignable, so 0 was never available to
       mean anything else. */
    const iotdata_content_manifest_t sig = { .id = 0x001004u, .size = 2048u, .sig_id = IOTDATA_CONTENT_SIG_NONE };
    ASSERT_TRUE(iotdata_content_manifest_encode(buf, sizeof(buf), &sig) > 0 && iotdata_content_manifest_decode(buf, IOTDATA_CONTENT_MANIFEST_SIZE, &got), "a signature stream's manifest packs");
    ASSERT_EQ_U(got.sig_id, IOTDATA_CONTENT_SIG_NONE, "and says so by naming no stream");

    PASS();
}

/* RANGES and CHUNKS (NOTES_CONTENT §4, §5): the two sub-kinds that actually move bytes, and the
   first thing the transfer step needs. What is worth pinning on the wire is the ARITHMETIC, since
   neither carries a range count and both derive it -- so a reader and a writer that disagree about
   the descriptor width or the run span disagree silently, with no field to catch them at it. */
static void test_node_content_ranges(void) {
    TEST("Node CONTENT RANGES, derived count");

    uint8_t buf[240];
    const iotdata_content_range_t want[] = { { .start = 0u, .count = 4u }, { .start = 96u, .count = 255u }, { .start = 0xFFFFu, .count = 1u } };
    const size_t n = iotdata_content_ranges_encode(buf, sizeof(buf), 3u, 0x001003u, 5u, want, 3u);
    ASSERT_EQ_U(n, IOTDATA_CONTENT_RANGES_SIZE + 3u * IOTDATA_CONTENT_RANGE_SIZE, "five bytes plus three per range");
    ASSERT_EQ_U(n, 14u, "fourteen, stated as a number so the widths cannot drift unnoticed");

    uint8_t kind = 0xFF, tag = 0xFF;
    uint32_t id = 0;
    ASSERT_TRUE(iotdata_content_header_decode(buf, n, &kind, &tag, &id), "the shared header parses");
    ASSERT_EQ_U(kind, IOTDATA_CONTENT_RANGES, "sub-kind 0x1");
    ASSERT_EQ_U(tag, 3u, "and the tag here is the REQUESTER'S ATTEMPT, not a generation");
    ASSERT_EQ_U(id, 0x001003u, "for this content-id");

    ASSERT_EQ_U(iotdata_content_ranges_count(n), 3u, "three ranges, derived from the length alone");
    iotdata_content_range_t got;
    ASSERT_TRUE(iotdata_content_ranges_get(buf, n, 0, &got) && got.start == 0u && got.count == 4u, "range 0: the first four chunks");
    /* A u8 count is the whole point of the three-byte descriptor (§5): one of them asks for a
       255-chunk run, which `start` could never have been narrowed to allow. */
    ASSERT_TRUE(iotdata_content_ranges_get(buf, n, 1, &got) && got.start == 96u && got.count == 255u, "range 1: a 255-chunk run in three bytes");
    ASSERT_TRUE(iotdata_content_ranges_get(buf, n, 2, &got) && got.start == 0xFFFFu, "range 2: and the last addressable chunk, so u16 start survives the trip");
    ASSERT_TRUE(!iotdata_content_ranges_get(buf, n, 3, &got), "and there is no fourth");

    /* MAXFRAMES: 0 means 1, so a zeroed or forgotten field is conservative rather than bursty. */
    ASSERT_EQ_U(iotdata_content_ranges_maxframes(buf, n), 5u, "the ceiling this request stated");
    ASSERT_EQ_U(buf[4] & 0x0Fu, 0u, "and the reserved low nibble went out zero -- hygiene, not a guarantee");
    const size_t z = iotdata_content_ranges_encode(buf, sizeof(buf), 0u, 0x001003u, 0u, want, 1u);
    ASSERT_EQ_U(iotdata_content_ranges_maxframes(buf, z), 1u, "a FORGOTTEN maxframes reads as one frame, not as none and not as sixteen");
    ASSERT_EQ_U(iotdata_content_ranges_maxframes(NULL, 0u), 1u, "and so does asking about nothing at all");
    /* CLAMPED, not refused: a ceiling too generous to state is still a ceiling, and the most that
       can be said is "as many as you can". Contrast the tag, which is refused -- see below. */
    const size_t c = iotdata_content_ranges_encode(buf, sizeof(buf), 0u, 0x001003u, 200u, want, 1u);
    ASSERT_TRUE(c != 0u, "a roomy window does not refuse to ask");
    ASSERT_EQ_U(iotdata_content_ranges_maxframes(buf, c), IOTDATA_CONTENT_MAXFRAMES_MAX, "it saturates at fifteen");

    /* A REQUEST FOR NOTHING IS NOT A REQUEST, and one bad descriptor refuses the whole value
       rather than being quietly dropped from it: the requester would otherwise sit waiting for
       chunks it never actually asked for. */
    const iotdata_content_range_t empty[] = { { .start = 0u, .count = 4u }, { .start = 8u, .count = 0u } };
    ASSERT_EQ_U(iotdata_content_ranges_encode(buf, sizeof(buf), 0u, 0x001003u, 1u, empty, 2u), 0u, "a zero-count range refuses the whole value");
    ASSERT_EQ_U(iotdata_content_ranges_encode(buf, IOTDATA_CONTENT_RANGES_SIZE + 2u, 0u, 0x001003u, 1u, want, 1u), 0u, "and a value one byte short of a descriptor refuses, not clips");
    ASSERT_EQ_U(iotdata_content_ranges_encode(buf, sizeof(buf), 16u, 0x001003u, 1u, want, 1u), 0u, "a tag past its nibble IS refused: a wrong value, not a saturated one");

    /* ASKING FOR NOTHING AT ALL still encodes, and is the smallest legal value: five bytes. That
       is what a requester sends when it has a window open and no holes left to fill. */
    ASSERT_EQ_U(iotdata_content_ranges_encode(buf, sizeof(buf), 1u, 0x001003u, 1u, NULL, 0u), IOTDATA_CONTENT_RANGES_SIZE, "no ranges is five bytes");
    ASSERT_EQ_U(iotdata_content_ranges_count(IOTDATA_CONTENT_RANGES_SIZE), 0u, "and reads back as no ranges");

    /* §5's table: a RANGES frame with four ranges is 17 bytes of overhead and no data. */
    ASSERT_EQ_U(IOTDATA_CONTENT_RANGES_SIZE + 4u * IOTDATA_CONTENT_RANGE_SIZE, 17u, "four ranges is seventeen bytes, as the airtime table says");

    PASS();
}

static void test_node_content_chunks(void) {
    TEST("Node CONTENT CHUNKS, self-delimiting runs");

    uint8_t buf[240], data[256];
    for (size_t i = 0; i < sizeof(data); i++)
        data[i] = (uint8_t)(i & 0xFFu);

    /* §4's frame budget, which is the arithmetic the whole transfer is paced by. 233 bytes of TLV
       value: the header takes 4, a descriptor 3 and the check 2, so SEVEN chunks fit EXACTLY. */
    ASSERT_EQ_U(iotdata_content_chunks_capacity(233u - IOTDATA_CONTENT_CHUNKS_SIZE), 7u, "seven chunks in one run, on a 240-byte frame");
    ASSERT_EQ_U(iotdata_content_chunks_capacity(232u - IOTDATA_CONTENT_CHUNKS_SIZE), 6u, "and not a byte to spare: the check has its two");
    ASSERT_EQ_U(iotdata_content_chunks_capacity(IOTDATA_CONTENT_RANGE_SIZE), 0u, "a descriptor with no room for a chunk is no run at all");
    ASSERT_EQ_U(iotdata_content_chunks_capacity(IOTDATA_CONTENT_RANGE_SIZE + IOTDATA_CONTENT_CHUNK_BYTES + IOTDATA_CONTENT_CHECK_SIZE - 1u), 0u, "nor is a run with a PARTIAL chunk after it, or half a check");
    ASSERT_EQ_U(iotdata_content_chunks_capacity(IOTDATA_CONTENT_RANGE_SIZE + IOTDATA_CONTENT_CHUNK_BYTES + IOTDATA_CONTENT_CHECK_SIZE), 1u, "one whole one with its check is");
    for (size_t room = 0; room < IOTDATA_CONTENT_RANGE_SIZE + IOTDATA_CONTENT_CHUNK_BYTES + IOTDATA_CONTENT_CHECK_SIZE; room++)
        ASSERT_EQ_U(iotdata_content_chunks_capacity(room), 0u, "and no room is no chunks, however little of it there is");

    size_t at = iotdata_content_chunks_begin(buf, sizeof(buf), 3u, 0x001003u);
    ASSERT_EQ_U(at, IOTDATA_CONTENT_CHUNKS_SIZE, "a CHUNKS value opens with the header and nothing else");
    uint8_t kind = 0xFF, tag = 0xFF;
    uint32_t id = 0;
    ASSERT_TRUE(iotdata_content_header_decode(buf, at, &kind, &tag, &id) && kind == IOTDATA_CONTENT_CHUNKS, "sub-kind 0x2");
    ASSERT_EQ_U(tag, 3u, "and the tag is the REQUEST'S tag, echoed back -- which is how a requester tells a fresh answer from a replay");

    /* TWO RUNS, because that is the case the arithmetic can get wrong: the second descriptor has
       to be found by walking the first run's data, there being no count field to jump by. */
    const size_t r0 = iotdata_content_chunks_run_put(buf, sizeof(buf), at, 0u, 3u, data, 3u * 32u);
    ASSERT_EQ_U(r0, IOTDATA_CONTENT_RANGE_SIZE + 3u * 32u, "a three-chunk run is its descriptor plus 96 bytes");
    at += r0;
    const size_t r1 = iotdata_content_chunks_run_put(buf, sizeof(buf), at, 400u, 2u, &data[128], 2u * 32u);
    ASSERT_EQ_U(r1, IOTDATA_CONTENT_RANGE_SIZE + 2u * 32u, "and a two-chunk run its own");
    at += r1;
    ASSERT_EQ_U(at, 4u + 3u + 96u + 3u + 64u, "170 bytes of value");
    ASSERT_TRUE(!iotdata_content_chunks_valid(buf, at), "which nobody has closed yet, so it is not valid");

    /* THE CHECK (I.59). Its own published value first, so that a wrong table cannot agree with itself. */
    ASSERT_EQ_U(iotdata_content_check((const uint8_t *)"123456789", 9u), 0xBB3Du, "CRC-16/ARC, by its published check value");
    ASSERT_EQ_U(iotdata_content_chunks_end(buf, at + 1u, at), 0u, "no room for both its bytes is no check");
    ASSERT_EQ_U(iotdata_content_chunks_end(buf, sizeof(buf), at), IOTDATA_CONTENT_CHECK_SIZE, "and with room it is two bytes");
    at += IOTDATA_CONTENT_CHECK_SIZE;

    ASSERT_TRUE(iotdata_content_chunks_valid(buf, at), "the value ends exactly on a run boundary, and the check behind it agrees");
    size_t runs = 0, chunks = 0;
    iotdata_content_chunks_tally(buf, at, &runs, &chunks);
    ASSERT_EQ_U(runs, 2u, "two runs, derived by walking");
    ASSERT_EQ_U(chunks, 5u, "five chunks between them");

    size_t cursor = 0;
    uint16_t start = 0xFFFFu;
    uint8_t count = 0;
    const uint8_t *got = NULL;
    ASSERT_TRUE(iotdata_content_chunks_next(buf, at, &cursor, &start, &count, &got), "run 0 walks out");
    ASSERT_TRUE(start == 0u && count == 3u, "at chunk 0, three of them");
    ASSERT_TRUE(got != NULL && memcmp(got, data, 96u) == 0, "with its 96 bytes intact");
    ASSERT_TRUE(got == &buf[IOTDATA_CONTENT_CHUNKS_SIZE + IOTDATA_CONTENT_RANGE_SIZE], "handed out IN PLACE, uncopied, as a manifest's name is");
    ASSERT_TRUE(iotdata_content_chunks_next(buf, at, &cursor, &start, &count, &got), "run 1 walks out after it");
    ASSERT_TRUE(start == 400u && count == 2u, "at chunk 400 -- NON-CONTIGUOUS, which costs nothing since each run goes to its own offset");
    ASSERT_TRUE(got != NULL && memcmp(got, &data[128], 64u) == 0, "with its own bytes");
    ASSERT_TRUE(!iotdata_content_chunks_next(buf, at, &cursor, &start, &count, &got), "and the walk ends at the check, which is too short to be a run");

    /* ONE WRONG BYTE, WHEREVER IT IS AND WHATEVER IT BECAME, which is what the radio module does to a frame it has cut. All of
       them and not a sample: this is the one thing the check is there for. */
    size_t missed = 0;
    for (size_t i = 0; i < at; i++)
        for (unsigned x = 1u; x < 256u; x++) {
            buf[i] = (uint8_t)(buf[i] ^ x);
            missed += iotdata_content_chunks_valid(buf, at) ? 1u : 0u;
            buf[i] = (uint8_t)(buf[i] ^ x);
        }
    ASSERT_EQ_U(missed, 0u, "no single wrong byte is taken for a good frame");
    ASSERT_TRUE(iotdata_content_chunks_valid(buf, at), "and with them all put back it is good again");

    /* A SHORT FINAL CHUNK IS PADDED BY THE SENDER, which is what keeps the walk self-delimiting
       for a reader who has never seen the object's manifest -- the premise of a cache that answers
       promiscuously. The RECEIVER clamps from the size it was told. */
    at = iotdata_content_chunks_begin(buf, sizeof(buf), 1u, 0x001003u);
    const size_t tail = iotdata_content_chunks_run_put(buf, sizeof(buf), at, 10u, 2u, data, 32u + 4u);
    ASSERT_EQ_U(tail, IOTDATA_CONTENT_RANGE_SIZE + 64u, "36 bytes of object still occupy a 64-byte run");
    at += tail;
    at += iotdata_content_chunks_end(buf, sizeof(buf), at);
    ASSERT_TRUE(iotdata_content_chunks_valid(buf, at), "so the value is still exactly a whole number of runs");
    cursor = 0;
    ASSERT_TRUE(iotdata_content_chunks_next(buf, at, &cursor, &start, &count, &got) && count == 2u, "and the run still says two chunks");
    ASSERT_TRUE(memcmp(got, data, 36u) == 0, "the real bytes are there");
    bool padded = true;
    for (size_t i = 36u; i < 64u; i++)
        if (got[i] != 0u)
            padded = false;
    ASSERT_TRUE(padded, "and the remainder is ZEROS, so two holders answering the same request build the same bytes");
    ASSERT_EQ_U(iotdata_content_chunks_run_put(buf, sizeof(buf), at, 10u, 1u, data, 33u), 0u, "while data LONGER than the run it claims is a caller that miscounted, and refuses");

    /* TRUNCATION IS CAUGHT BEFORE A BYTE IS WRITTEN, which is the whole reason _valid() exists
       separately from the walk: a receiver that only walked would write a broken frame into its
       store one good run at a time. */
    ASSERT_TRUE(!iotdata_content_chunks_valid(buf, at - 1u), "a value one byte short is NOT valid");
    ASSERT_TRUE(!iotdata_content_chunks_valid(buf, at - IOTDATA_CONTENT_CHECK_SIZE), "nor is one without its check");
    ASSERT_TRUE(!iotdata_content_chunks_valid(buf, at + 1u), "nor one with something behind it, though the check is there and agrees");
    ASSERT_TRUE(!iotdata_content_chunks_valid(buf, IOTDATA_CONTENT_CHUNKS_SIZE + 2u), "nor is one that stops inside a descriptor");
    ASSERT_TRUE(iotdata_content_chunks_valid(buf, IOTDATA_CONTENT_CHUNKS_SIZE), "but a header with NO runs is valid: a responder served none of what was asked, which it may");
    ASSERT_EQ_U(iotdata_content_chunks_end(buf, sizeof(buf), IOTDATA_CONTENT_CHUNKS_SIZE), 0u, "and it is not closed either: there is nothing in it to check");
    ASSERT_TRUE(!iotdata_content_chunks_valid(buf, IOTDATA_CONTENT_CHUNKS_SIZE - 1u), "and something too short to be a header is not");

    /* AND THE WALK'S OWN GUARDS, ASSERTED DIRECTLY RATHER THAN THROUGH _valid(). Both of these
       were caught by _valid() only incidentally -- its `last == vlen` check happens to fail for
       the same inputs, so removing either guard left _valid() still right and the mutation
       unnoticed (friction P.21). It matters because `_next()` is what hands a caller a POINTER and
       a LENGTH to copy from, and nothing obliges that caller to have called _valid() first: this
       bound check is the memory safety, not a tidiness check. Hand-built bytes, which pins the
       layout independently of the encoder above. */
    uint8_t raw[16] = { 0 };
    ASSERT_EQ_U(iotdata_content_chunks_begin(raw, sizeof(raw), 0u, 0x001003u), IOTDATA_CONTENT_CHUNKS_SIZE, "a header in a hand-built value");
    raw[4] = 0u; /* start = 0 */
    raw[5] = 0u;
    raw[6] = 9u; /* count = 9 chunks = 288 bytes of data, in a 16-byte value */
    cursor = 0;
    got = NULL;
    ASSERT_TRUE(!iotdata_content_chunks_next(raw, sizeof(raw), &cursor, &start, &count, &got), "a run claiming more data than the value holds is REFUSED by the walk itself");
    ASSERT_TRUE(got == NULL, "and no pointer past the end is handed out");
    ASSERT_TRUE(!iotdata_content_chunks_valid(raw, sizeof(raw)), "so the value is not valid either");
    raw[6] = 1u; /* 3 + 32 > 16 still, so one chunk does not fit this value either */
    cursor = 0;
    ASSERT_TRUE(!iotdata_content_chunks_next(raw, sizeof(raw), &cursor, &start, &count, &got), "one chunk too many is refused on the same ground");

    uint8_t zero[8] = { 0 };
    cursor = 0;
    ASSERT_TRUE(!iotdata_content_chunks_next(zero, sizeof(zero), &cursor, &start, &count, &got), "a ZERO-count run is refused by the walk: a run of no chunks is not a run");
    ASSERT_TRUE(!iotdata_content_chunks_valid(zero, sizeof(zero)), "so a value carrying one is not valid");

    /* §5's frame table, ALL THREE ROWS, in the one place a drift in any of these constants would
       show up. `frame` is the 5 bytes of frame header and presence plus the 2-byte TLV header that
       every row carries on top of its value -- which is what makes a 233-byte value a 240-byte
       frame. Asserting the rows is how the 202 in the second one was found to be a 209 totalled
       without that 7 (fixed in NOTES_CONTENT 2026-12-10). The check has added 2 to the first two (I.59). */
    const size_t frame = 5u + 2u;
    ASSERT_EQ_U(IOTDATA_CONTENT_CHUNKS_SIZE + IOTDATA_CONTENT_RANGE_SIZE + 7u * 32u + IOTDATA_CONTENT_CHECK_SIZE + frame, 240u, "one run of seven chunks is 240 of 240: a full data frame, none spare");
    ASSERT_EQ_U(IOTDATA_CONTENT_CHUNKS_SIZE + 2u * IOTDATA_CONTENT_RANGE_SIZE + 6u * 32u + IOTDATA_CONTENT_CHECK_SIZE + frame, 211u, "two runs carry a whole chunk LESS -- a standing incentive to ask contiguously");
    ASSERT_EQ_U(IOTDATA_CONTENT_RANGES_SIZE + 4u * IOTDATA_CONTENT_RANGE_SIZE + frame, 24u, "and a four-range request is 24 bytes: asking is nearly free, which is what paces the transfer");

    /* THE FIRST RUNG'S OBJECT, pinned here because the whole first transfer test depends on it
       being one frame: 128 bytes is four chunks, four chunks is 137 bytes of value, and that fits
       a 240-byte frame with room to spare -- so one RANGES asks for all of it and one CHUNKS
       answers, with no assembly, no holes and no ordering question anywhere. */
    ASSERT_EQ_U(iotdata_content_chunks_for(128u), 4u, "128 bytes is four chunks");
    at = iotdata_content_chunks_begin(buf, sizeof(buf), 1u, 0x001003u);
    at += iotdata_content_chunks_run_put(buf, sizeof(buf), at, 0u, 4u, data, 128u);
    at += iotdata_content_chunks_end(buf, sizeof(buf), at);
    ASSERT_EQ_U(at, 137u, "and the whole object is 137 bytes of CHUNKS value, in ONE run");
    ASSERT_TRUE(iotdata_content_chunks_valid(buf, at), "whole");
    iotdata_content_chunks_tally(buf, at, &runs, &chunks);
    ASSERT_TRUE(runs == 1u && chunks == 4u, "one run, four chunks, one frame");

    PASS();
}

/* The INVENTORY sub-kind (NOTES_CONTENT §15): what a node HAS, as CONTENT's own answer rather than
   a per-object row inside STATUS. The two things worth pinning on the wire are that the HEADER
   carries the question -- tag = scope, id = selection -- and that the entry is a fixed thirteen
   bytes, so the count is derived and cannot disagree with the payload. */
static void test_node_content_inventory(void) {
    TEST("Node CONTENT INVENTORY, packed positional");

    uint8_t buf[128];
    ASSERT_EQ_U(iotdata_content_header_encode(buf, sizeof(buf), IOTDATA_CONTENT_INVENTORY, IOTDATA_NODE_CONTENT_SCOPE_ITEMS, IOTDATA_CONTENT_INVENTORY_ALL), IOTDATA_CONTENT_HEADER_SIZE, "the shared header, four bytes like every sub-kind");

    const iotdata_content_inventory_item_t put = {
        .id = 0x001003u,
        .state = IOTDATA_CONTENT_STATE_FETCHING,
        .flags = IOTDATA_CONTENT_INVENTORY_FLAG_DESCRIBED | IOTDATA_CONTENT_INVENTORY_FLAG_PERSISTENT,
        .size = 448u,
        .held = 96u,
        .since_s = 7u,
    };
    ASSERT_EQ_U(iotdata_content_inventory_item_encode(&buf[IOTDATA_CONTENT_HEADER_SIZE], sizeof(buf) - IOTDATA_CONTENT_HEADER_SIZE, &put), IOTDATA_CONTENT_INVENTORY_ITEM_SIZE, "thirteen bytes, and no name or hash among them");
    const size_t vlen = (size_t)IOTDATA_CONTENT_HEADER_SIZE + (size_t)IOTDATA_CONTENT_INVENTORY_ITEM_SIZE;

    uint8_t kind = 0xFF, tag = 0xFF;
    uint32_t id = 0xFFFFFFu;
    ASSERT_TRUE(iotdata_content_header_decode(buf, vlen, &kind, &tag, &id), "the header reads back");
    ASSERT_EQ_U(kind, IOTDATA_CONTENT_INVENTORY, "sub-kind 0x3");
    ASSERT_EQ_U(tag, IOTDATA_NODE_CONTENT_SCOPE_ITEMS, "the TAG is the SCOPE: which question this answers");
    ASSERT_EQ_U(id, IOTDATA_CONTENT_INVENTORY_ALL, "the ID is the SELECTION, and 0 means all of them -- free because 0x000xxx is unassignable");

    ASSERT_EQ_U(iotdata_content_inventory_item_count(vlen), 1u, "one entry, derived from the length");
    iotdata_content_inventory_item_t got;
    ASSERT_TRUE(iotdata_content_inventory_item_decode(buf, vlen, 0, &got), "entry 0 reads back");
    ASSERT_EQ_U(got.id, put.id, "id");
    ASSERT_EQ_U(got.state, put.state, "state");
    ASSERT_EQ_U(got.flags, put.flags, "flags");
    ASSERT_EQ_U(got.size, put.size, "size, in BYTES -- the width and unit MANIFEST's own size uses");
    ASSERT_EQ_U(got.held, put.held, "held, likewise, so a short final chunk costs no precision");
    ASSERT_EQ_U(got.since_s, put.since_s, "and when it last moved");
    ASSERT_TRUE(!iotdata_content_inventory_item_decode(buf, vlen, 1, &got), "and there is no second entry to read");

    /* SELECTION BY ID travels in the header, so a reply about one object looks like every other
       sub-kind: the id in the header IS that object's. */
    ASSERT_TRUE(iotdata_content_header_encode(buf, sizeof(buf), IOTDATA_CONTENT_INVENTORY, IOTDATA_NODE_CONTENT_SCOPE_MANIFESTS, 0x001003u) != 0, "a selected answer packs");
    ASSERT_TRUE(iotdata_content_header_decode(buf, sizeof(buf), &kind, &tag, &id) && tag == IOTDATA_NODE_CONTENT_SCOPE_MANIFESTS && id == 0x001003u, "and names both the scope and the one object");

    /* REFUSED, NOT CLIPPED, as a manifest is: a truncated entry is not a smaller entry. */
    ASSERT_EQ_U(iotdata_content_inventory_item_encode(buf, IOTDATA_CONTENT_INVENTORY_ITEM_SIZE - 1u, &put), 0u, "a value one byte short refuses");
    const iotdata_content_inventory_item_t wide = { .id = 0x1000000u };
    ASSERT_EQ_U(iotdata_content_inventory_item_encode(buf, sizeof(buf), &wide), 0u, "and an id past u24 refuses");
    ASSERT_EQ_U(iotdata_content_inventory_item_count(IOTDATA_CONTENT_HEADER_SIZE), 0u, "a header with no entries is an answer with no entries");

    /* CAPACITY is what a builder asks before it starts: the largest TLV value holds eighteen. */
    ASSERT_EQ_U(iotdata_content_inventory_item_capacity(IOTDATA_TLV_VALUE_MAX), (IOTDATA_TLV_VALUE_MAX - IOTDATA_CONTENT_HEADER_SIZE) / IOTDATA_CONTENT_INVENTORY_ITEM_SIZE, "capacity is derived, not stated twice");

    PASS();
}

/* THE MANIFESTS SCOPE'S ENTRY IS A WHOLE MANIFEST VALUE, NESTED (§15), which is the one claim this
   needs to establish: there is no second encoding of a manifest, so the two cannot disagree. */
static void test_node_content_inventory_manifests(void) {
    TEST("Node CONTENT INVENTORY, the manifests scope: nested manifest values");

    uint8_t buf[256];
    size_t at = iotdata_content_header_encode(buf, sizeof(buf), IOTDATA_CONTENT_INVENTORY, IOTDATA_NODE_CONTENT_SCOPE_MANIFESTS, IOTDATA_CONTENT_INVENTORY_ALL);
    ASSERT_EQ_U(at, IOTDATA_CONTENT_HEADER_SIZE, "the same shared header");

    /* PACKED BY THE MANIFEST'S OWN PACKER, not by anything this scope owns. */
    const iotdata_content_manifest_t one = { .id = 0x001003u, .generation = 5u, .size = 448u, .hash = 0xABCDEF0123456789u, .sig_id = 0x001009u, .expiry_m = 60u, .encoding = 0x10u, .name = "image-0.9.11" };
    const iotdata_content_manifest_t two = { .id = 0x601001u, .generation = 0u, .size = 64u, .hash = 1u, .sig_id = IOTDATA_CONTENT_SIG_NONE, .expiry_m = IOTDATA_CONTENT_EXPIRY_INDEFINITE, .name = "" };
    size_t n = iotdata_content_manifest_encode(&buf[at], sizeof(buf) - at, &one);
    ASSERT_EQ_U(n, (size_t)IOTDATA_CONTENT_MANIFEST_SIZE + strlen(one.name), "entry 0 is a manifest value, header and all");
    at += n;
    n = iotdata_content_manifest_encode(&buf[at], sizeof(buf) - at, &two);
    ASSERT_EQ_U(n, (size_t)IOTDATA_CONTENT_MANIFEST_SIZE, "entry 1 is one with no name, which is the minimum 22");
    at += n;

    /* SELF-DELIMITING, so the walk needs no entry count and no per-entry length: 21 fixed bytes
       then a NUL-terminated name, which is what the name was made NUL-terminated for. */
    ASSERT_EQ_U(iotdata_content_inventory_manifest_count(buf, at), 2u, "two entries, counted by walking because nothing else could count them");

    size_t cursor = 0;
    iotdata_content_manifest_t got;
    ASSERT_TRUE(iotdata_content_inventory_manifest_next(buf, at, &cursor, &got), "entry 0 reads back");
    ASSERT_EQ_U(got.id, one.id, "id");
    ASSERT_EQ_U(got.generation, one.generation, "the nested header's TAG is still the generation, not the scope -- the scope is the OUTER tag");
    ASSERT_EQ_U(got.size, one.size, "size");
    ASSERT_EQ_U(got.hash, one.hash, "the gross hash, which no item record carries");
    ASSERT_EQ_U(got.sig_id, one.sig_id, "the signature stream, likewise");
    ASSERT_EQ_U(got.expiry_m, one.expiry_m, "and the expiry, which the items scope deliberately has not got");
    ASSERT_TRUE(strcmp(got.name, one.name) == 0, "THE NAME, which is the whole reason this scope exists");
    ASSERT_TRUE(got.name >= (const char *)buf && got.name < (const char *)buf + sizeof(buf), "and it POINTS INTO the value: nothing is copied");

    ASSERT_TRUE(iotdata_content_inventory_manifest_next(buf, at, &cursor, &got), "entry 1 reads back");
    ASSERT_EQ_U(got.id, two.id, "the second id");
    ASSERT_TRUE(strcmp(got.name, "") == 0, "a lone NUL is no name and reads as empty, not as the end of the walk");
    ASSERT_EQ_U(cursor, at, "and the cursor has reached the end of the value exactly");
    ASSERT_TRUE(!iotdata_content_inventory_manifest_next(buf, at, &cursor, &got), "so there is no third");

    /* A TRUNCATED TAIL ENDS THE WALK rather than being read as an entry: there is no per-entry
       length to resynchronise on, so a reader that cannot find this entry's end does not know
       where the next one starts, and guessing would invent manifests. */
    cursor = 0;
    ASSERT_TRUE(iotdata_content_inventory_manifest_next(buf, at - 1u, &cursor, &got), "a value one byte short still yields the first");
    ASSERT_TRUE(!iotdata_content_inventory_manifest_next(buf, at - 1u, &cursor, &got), "and stops at the one whose terminator fell outside");

    /* AND A HEADER ALONE IS AN ANSWER: "I offer nothing" is a fact, which is exactly what made
       refusing an unknown scope a different thing from answering an empty one. */
    ASSERT_EQ_U(iotdata_content_inventory_manifest_count(buf, IOTDATA_CONTENT_HEADER_SIZE), 0u, "a header with no entries carries no manifests");

    PASS();
}

/* THE REQUEST'S SELECTION, which is the OTHER byte string in this sub-kind and is read nowhere
   else: `[scope][id:u24]*`. Its whole job is to decide what the answer's header then says, so the
   two are tested together -- a header that disagreed with the filter would answer one question and
   label it another. */
static void test_node_content_inventory_selection(void) {
    TEST("Node CONTENT INVENTORY, the selection: all, one, or a set");

    /* NOTHING SELECTED IS EVERYTHING, which is why ITEMS is scope 0: the question with no
       qualifier lands on the superset. */
    ASSERT_EQ_U(iotdata_content_inventory_select_scope(NULL, 0u), IOTDATA_NODE_CONTENT_SCOPE_ITEMS, "no selection at all is the unqualified question");
    ASSERT_EQ_U(iotdata_content_inventory_select_count(NULL, 0u), 0u, "and names no object");
    ASSERT_EQ_U(iotdata_content_inventory_select_header(NULL, 0u), IOTDATA_CONTENT_INVENTORY_ALL, "so the answer's header says ALL");

    const uint8_t scope_only[] = { IOTDATA_NODE_CONTENT_SCOPE_MANIFESTS };
    ASSERT_EQ_U(iotdata_content_inventory_select_scope(scope_only, sizeof(scope_only)), IOTDATA_NODE_CONTENT_SCOPE_MANIFESTS, "a lone scope byte asks the other question");
    ASSERT_EQ_U(iotdata_content_inventory_select_header(scope_only, sizeof(scope_only)), IOTDATA_CONTENT_INVENTORY_ALL, "of everything in it");

    /* ONE ID: the header NAMES it, because three bytes can and naming it is strictly better than
       saying "a set". A set of one is this case. */
    const uint8_t one[] = { IOTDATA_NODE_CONTENT_SCOPE_ITEMS, 0x1Au, 0x2Bu, 0x3Cu };
    ASSERT_EQ_U(iotdata_content_inventory_select_count(one, sizeof(one)), 1u, "one id named");
    ASSERT_EQ_U(iotdata_content_inventory_select_header(one, sizeof(one)), 0x1A2B3Cu, "and the header names it");
    ASSERT_TRUE(iotdata_content_inventory_select_has(one, sizeof(one), 0x1A2B3Cu), "it is in the selection");
    ASSERT_TRUE(!iotdata_content_inventory_select_has(one, sizeof(one), 0x1A2B3Du), "and its neighbour is not");

    /* TWO OR MORE: the header cannot name them and does not try. What it must NOT say is ALL --
       that would present a narrowed list as a node's whole inventory, and a consumer caching it
       would be wrong with nothing to notice. */
    const uint8_t set[] = { IOTDATA_NODE_CONTENT_SCOPE_ITEMS, 0x1Au, 0x2Bu, 0x3Cu, 0x4Du, 0x5Eu, 0x6Fu };
    ASSERT_EQ_U(iotdata_content_inventory_select_count(set, sizeof(set)), 2u, "two ids named");
    ASSERT_EQ_U(iotdata_content_inventory_select_header(set, sizeof(set)), IOTDATA_CONTENT_INVENTORY_SET, "and the header says SET, which is neither of the other two readings");
    ASSERT_TRUE(iotdata_content_inventory_select_has(set, sizeof(set), 0x1A2B3Cu) && iotdata_content_inventory_select_has(set, sizeof(set), 0x4D5E6Fu), "both are in it");
    ASSERT_TRUE(!iotdata_content_inventory_select_has(set, sizeof(set), 0x2B3C4Du), "and an id straddling the two is not: the ids are positioned, not searched for");

    /* THE SENTINELS ARE THE TWO ENDS OF WHAT §4 LEAVES UNASSIGNABLE: station 0x000 and station
       0xFFF. SET is the top one because 0x000xxx is already the local scratch namespace. */
    ASSERT_EQ_U(IOTDATA_CONTENT_INVENTORY_ALL >> 12, 0x000u, "ALL is in station 0x000, which no node may own");
    ASSERT_EQ_U(IOTDATA_CONTENT_INVENTORY_SET >> 12, (uint32_t)IOTDATA_STATION_BROADCAST, "and SET is in the broadcast station, which no node may own either");

    /* A ZERO NAMES NOTHING. It is "unsaid" in every medium that fills a selection, so a selection
       of zeros is the unqualified question rather than a question about nothing. */
    const uint8_t zeros[] = { IOTDATA_NODE_CONTENT_SCOPE_ITEMS, 0u, 0u, 0u, 0u, 0u, 0u };
    ASSERT_EQ_U(iotdata_content_inventory_select_count(zeros, sizeof(zeros)), 0u, "zeros name nothing");
    ASSERT_EQ_U(iotdata_content_inventory_select_header(zeros, sizeof(zeros)), IOTDATA_CONTENT_INVENTORY_ALL, "so the answer is everything, and says so");

    const uint8_t mixed[] = { IOTDATA_NODE_CONTENT_SCOPE_ITEMS, 0u, 0u, 0u, 0x4Du, 0x5Eu, 0x6Fu };
    ASSERT_EQ_U(iotdata_content_inventory_select_count(mixed, sizeof(mixed)), 1u, "a zero beside a real id is skipped, not counted");
    ASSERT_EQ_U(iotdata_content_inventory_select_header(mixed, sizeof(mixed)), 0x4D5E6Fu, "and the one that is left is named");

    /* A TRAILING PARTIAL ID IS NOT AN ID: two bytes cannot be read as three and the value has no
       length field to resynchronise against. */
    const uint8_t partial[] = { IOTDATA_NODE_CONTENT_SCOPE_ITEMS, 0x1Au, 0x2Bu, 0x3Cu, 0x4Du, 0x5Eu };
    ASSERT_EQ_U(iotdata_content_inventory_select_count(partial, sizeof(partial)), 1u, "the whole id counts and the two spare bytes do not");
    ASSERT_EQ_U(iotdata_content_inventory_select_header(partial, sizeof(partial)), 0x1A2B3Cu, "so it is a set of one");
    ASSERT_TRUE(!iotdata_content_inventory_select_has(partial, sizeof(partial), 0x4D5E00u), "and the fragment selects nothing, under any reading of its missing byte");

    PASS();
}

static void test_node_content_manifest_refusals(void) {
    TEST("Node CONTENT MANIFEST, what it refuses");

    uint8_t buf[128];
    const iotdata_content_manifest_t m = { .id = 0x001003u, .size = 448u, .sig_id = 0x001004u, .name = "x" };
    const size_t n = iotdata_content_manifest_encode(buf, sizeof(buf), &m);
    ASSERT_EQ_U(n, IOTDATA_CONTENT_MANIFEST_SIZE + 1u, "the reference manifest is 23 bytes");

    /* NEVER TRUNCATED TO FIT: a half-stated offer is not a smaller offer. */
    for (size_t room = 0; room < n; room++)
        ASSERT_EQ_U(iotdata_content_manifest_encode(buf, room, &m), 0u, "a buffer one byte short writes nothing");
    ASSERT_EQ_U(iotdata_content_manifest_encode(buf, n, &m), n, "and exactly enough writes it");

    /* Fields wider than their wire width are the caller's mistake, not something to silently mask
       off -- a size of 0x1000000 that packed as 0 would advertise an empty object. */
    const iotdata_content_manifest_t big = { .id = 0x001003u, .size = IOTDATA_CONTENT_SIZE_MAX + 1u };
    ASSERT_EQ_U(iotdata_content_manifest_encode(buf, sizeof(buf), &big), 0u, "a size past u24 is refused");
    const iotdata_content_manifest_t bigid = { .id = IOTDATA_CONTENT_ID_MAX + 1u, .size = 32u };
    ASSERT_EQ_U(iotdata_content_manifest_encode(buf, sizeof(buf), &bigid), 0u, "and so is an id past u24");
    const iotdata_content_manifest_t bigtag = { .id = 0x001003u, .size = 32u, .generation = 16u };
    ASSERT_EQ_U(iotdata_content_manifest_encode(buf, sizeof(buf), &bigtag), 0u, "the tag is four bits, and 16 is not one");

    /* A value SHORTER than 22 bytes cannot be a manifest whatever it holds. */
    (void)iotdata_content_manifest_encode(buf, sizeof(buf), &m);
    iotdata_content_manifest_t got;
    for (size_t vlen = 0; vlen < IOTDATA_CONTENT_MANIFEST_SIZE; vlen++)
        ASSERT_TRUE(!iotdata_content_manifest_decode(buf, vlen, &got), "a short value is not a manifest");

    /* WRONG SUB-KIND, RIGHT LENGTH. A RANGES value of 22 bytes is well-formed as RANGES and must
       not be read as the manifest it is not -- which is what switching on the nibble is for. */
    (void)iotdata_content_header_encode(buf, sizeof(buf), IOTDATA_CONTENT_RANGES, 3u, 0x001003u);
    ASSERT_TRUE(!iotdata_content_manifest_decode(buf, IOTDATA_CONTENT_MANIFEST_SIZE, &got), "RANGES is not a MANIFEST");
    (void)iotdata_content_header_encode(buf, sizeof(buf), IOTDATA_CONTENT_CHUNKS, 3u, 0x001003u);
    ASSERT_TRUE(!iotdata_content_manifest_decode(buf, IOTDATA_CONTENT_MANIFEST_SIZE, &got), "nor is CHUNKS");

    /* AN UNTERMINATED NAME IS NOT A MANIFEST. There is no length field to consult for a second
       opinion about where the name ends, which is exactly the property that choice was made for --
       so a value whose tail is all name and no terminator has to be refused rather than guessed at. */
    (void)iotdata_content_manifest_encode(buf, sizeof(buf), &m);
    memset(&buf[21], 'A', 8); /* clobber the terminator and run on */
    ASSERT_TRUE(!iotdata_content_manifest_decode(buf, 21u + 8u, &got), "no terminator inside the value");
    buf[28] = '\0';
    ASSERT_TRUE(iotdata_content_manifest_decode(buf, 21u + 8u, &got) && strcmp(got.name, "AAAAAAA") == 0, "and one at the last byte is enough");

    /* A LONGER VALUE IS ACCEPTED AND ITS TAIL IGNORED, which is the weak extensibility positional
       packing keeps for nothing: a field appended after the name is never read by a decoder that
       stops when it has consumed what it knows. New fields therefore go at the END. */
    const size_t base = iotdata_content_manifest_encode(buf, sizeof(buf), &m);
    buf[base] = 0xAAu;
    buf[base + 1u] = 0xBBu;
    ASSERT_TRUE(iotdata_content_manifest_decode(buf, base + 2u, &got), "a value with an unknown tail still parses");
    ASSERT_TRUE(strcmp(got.name, "x") == 0, "and the name stops where its terminator says");

    PASS();
}

/* The two nibbles answer "can I decode this at all" without parsing a string, and the high bit of
   each tells a version problem from a scope problem. */
static void test_node_content_encoding(void) {
    TEST("Node CONTENT encoding nibbles");

    const uint8_t encoding = IOTDATA_CONTENT_ENCODING(IOTDATA_CONTENT_TYPE_BSDIFF, IOTDATA_CONTENT_COMPRESS_HEATSHRINK);
    ASSERT_EQ(encoding, 0x11, "type in the high nibble, compression in the low");
    ASSERT_EQ(iotdata_content_encoding_type(encoding), IOTDATA_CONTENT_TYPE_BSDIFF, "type reads back");
    ASSERT_EQ(iotdata_content_encoding_compression(encoding), IOTDATA_CONTENT_COMPRESS_HEATSHRINK, "and compression");
    ASSERT_TRUE(!iotdata_content_nibble_is_proprietary(iotdata_content_encoding_type(encoding)), "a standard value is not proprietary");

    const uint8_t own = IOTDATA_CONTENT_ENCODING(IOTDATA_CONTENT_NIBBLE_PROPRIETARY | 2u, IOTDATA_CONTENT_COMPRESS_NONE);
    ASSERT_TRUE(iotdata_content_nibble_is_proprietary(iotdata_content_encoding_type(own)), "and a proprietary one is");
    ASSERT_TRUE(!iotdata_content_nibble_is_proprietary(iotdata_content_encoding_compression(own)), "independently, per nibble");

    /* §4: chunks are 32 bytes, the index is u16, so the object ceiling is 2 MiB and the final
       chunk of anything else is short. */
    ASSERT_EQ_U(iotdata_content_chunks_for(0u), 0u, "nothing is no chunks");
    ASSERT_EQ_U(iotdata_content_chunks_for(1u), 1u, "one byte is one chunk");
    ASSERT_EQ_U(iotdata_content_chunks_for(32u), 1u, "and so is exactly one chunk's worth");
    ASSERT_EQ_U(iotdata_content_chunks_for(33u), 2u, "one byte over needs another");
    ASSERT_EQ_U(iotdata_content_chunks_for(448u), 14u, "the first test object: 14 chunks, two frames");
    ASSERT_EQ_U(iotdata_content_chunks_for(IOTDATA_CONTENT_OBJECT_MAX), IOTDATA_CONTENT_CHUNKS_MAX, "and the ceiling is the whole index");

    PASS();
}

/* VARIANT carries a whole variant suite as one key per FLAVOUR per variant: the key is
   [flavour:3][variant:4], so IDS is an array of u16 field ids with NO variant byte in front of it,
   LABELS is that variant's per-slot names and NAME is the variant's own. Round-trip the suite this
   build was compiled against, and pin the KEY arithmetic, which is new and is what a request now
   narrows by. */
static void test_node_variant_tlv(void) {
    TEST("Node VARIANT TLV, suite encode/decode");

    const iotdata_variant_def_t *const def = iotdata_get_variant(0);
    ASSERT_TRUE(def != NULL, "variant 0 defined");

    const size_t slots = iotdata_node_variant_slots(def->num_pres_bytes);
    ASSERT_TRUE(slots > 0 && slots <= IOTDATA_MAX_DATA_FIELDS, "slot count derived from presence bytes");
    const size_t stated = iotdata_node_variant_stated_slots(def);
    ASSERT_TRUE(stated <= slots, "trailing empty slots are trimmed");

    /* THE KEY IS THE ADDRESS, and it has to compose and decompose exactly, because a wrong nibble
       is a different variant rather than an error anybody sees. */
    ASSERT_EQ(IOTDATA_NODE_VARIANT_KEY(IOTDATA_NODE_VARIANT_IDS, 0), 0x00, "ids of variant 0 is 0x00");
    ASSERT_EQ(IOTDATA_NODE_VARIANT_KEY(IOTDATA_NODE_VARIANT_LABELS, 3), 0x13, "labels of variant 3 is 0x13");
    ASSERT_EQ(IOTDATA_NODE_VARIANT_KEY(IOTDATA_NODE_VARIANT_NAME, 14), 0x2E, "name of variant 14 is 0x2E");
    ASSERT_EQ(iotdata_node_variant_key_flavour(0x13), IOTDATA_NODE_VARIANT_LABELS, "and the flavour comes back out");
    ASSERT_EQ(iotdata_node_variant_key_index(0x13), 3, "and so does the index");
    ASSERT_EQ(iotdata_node_variant_key_flavour(0x93), 0x90, "the implementer's high bit stays with the flavour");
    ASSERT_EQ(iotdata_node_variant_key_index(0x93), 3, "and does not disturb the index");
    ASSERT_TRUE(iotdata_node_variant_key_is_all(0x1F), "index 15 is the wildcard");
    ASSERT_TRUE(!iotdata_node_variant_key_is_all(0x1E), "and 14 is a real variant, not one");

    /* WHAT A SELECTION ADMITS. Empty is everything, as it is for every other subject -- VARIANT's
       old ENTRY-only exception went when the key gained an index to narrow by. */
    ASSERT_TRUE(iotdata_node_variant_selected(NULL, 0, IOTDATA_NODE_VARIANT_IDS, 0), "empty selection: ids");
    ASSERT_TRUE(iotdata_node_variant_selected(NULL, 0, IOTDATA_NODE_VARIANT_LABELS, 7), "empty selection: labels too, which it did NOT before");
    ASSERT_TRUE(iotdata_node_variant_selected(NULL, 0, IOTDATA_NODE_VARIANT_NAME, 14), "empty selection: and names");
    const uint8_t sel_one[] = { 0x03 };
    ASSERT_TRUE(iotdata_node_variant_selected(sel_one, sizeof(sel_one), IOTDATA_NODE_VARIANT_IDS, 3), "0x03 wants variant 3's ids");
    ASSERT_TRUE(!iotdata_node_variant_selected(sel_one, sizeof(sel_one), IOTDATA_NODE_VARIANT_IDS, 4), "and not variant 4's");
    ASSERT_TRUE(!iotdata_node_variant_selected(sel_one, sizeof(sel_one), IOTDATA_NODE_VARIANT_LABELS, 3), "nor variant 3's labels");
    const uint8_t sel_all[] = { 0x1F };
    ASSERT_TRUE(iotdata_node_variant_selected(sel_all, sizeof(sel_all), IOTDATA_NODE_VARIANT_LABELS, 0), "0x1F wants every variant's labels");
    ASSERT_TRUE(iotdata_node_variant_selected(sel_all, sizeof(sel_all), IOTDATA_NODE_VARIANT_LABELS, 14), "every means 14 as well as 0");
    ASSERT_TRUE(!iotdata_node_variant_selected(sel_all, sizeof(sel_all), IOTDATA_NODE_VARIANT_IDS, 0), "and the wildcard does NOT cross flavours");

    uint8_t val[256];
    const size_t vlen = iotdata_node_variant_encode_ids(def, val, sizeof(val));
    ASSERT_TRUE(vlen > 0 && (vlen % 2u) == 0, "encoded: two bytes a slot, and no variant byte");
    ASSERT_EQ(vlen, stated * 2u, "so the length is exactly the stated slots");
    ASSERT_EQ(iotdata_node_variant_ids_count(val, vlen), stated, "the count is what was stated");

    /* every slot comes back as the field it went in as, in the same position -- including the
       trimmed tail, which must read as NONE rather than as something else */
    for (size_t i = 0; i < slots; i++)
        ASSERT_EQ(iotdata_node_variant_field_at(val, vlen, i), iotdata_node_variant_field_id(def->fields[i].type), "field id at its slot");
    ASSERT_EQ(iotdata_node_variant_field_at(val, vlen, slots + 5u), IOTDATA_NODE_VARIANT_FIELD_NONE, "past the end is NONE");

    /* big-endian on the wire, so a builder and a reader cannot disagree. SLOT 0 IS AT BYTE 0 NOW,
       which is the whole point of dropping the prefix and is the one off-by-one worth pinning. */
    if (vlen >= 2) {
        const uint16_t first = iotdata_node_variant_field_at(val, vlen, 0);
        ASSERT_EQ(val[0], (uint8_t)(first >> 8), "high byte first, at byte 0");
        ASSERT_EQ(val[1], (uint8_t)first, "then the low, at byte 1");
    }

    /* a value whose bytes do not pair up cannot be an array of u16 */
    const uint8_t odd[] = { 0x00, 0x00, 0x01 };
    ASSERT_EQ(iotdata_node_variant_ids_count(odd, sizeof(odd)), 0, "odd length rejected");
    ASSERT_EQ(iotdata_node_variant_encode_ids(def, val, 1), 0, "no room, no encode");

    /* LABELS: one per slot, each NUL-terminated, and index 0 is SLOT 0 rather than the variant */
    uint8_t nm[256];
    size_t slot = 0;
    const size_t nlen = iotdata_node_variant_encode_labels(def, &slot, nm, sizeof(nm));
    ASSERT_TRUE(nlen > 0, "labels encoded");
    ASSERT_EQ(nlen, iotdata_node_variant_labels_length(def, 0), "as long as the list says it is");
    ASSERT_EQ(slot, stated, "and all of it: the slot is left past the last one");
    for (size_t i = 0; i < stated; i++) {
        const char *const f = iotdata_node_variant_name_at(nm, nlen, i);
        const char *const want = (def->fields[i].label != NULL) ? def->fields[i].label : "";
        ASSERT_TRUE(f != NULL && strcmp(f, want) == 0, "index i is slot i, with no variant name in front");
    }
    ASSERT_TRUE(iotdata_node_variant_name_at(nm, nlen, stated + 9u) == NULL, "past the end is not stated");

    /* WHAT DOES NOT FIT IS OWED, NOT DROPPED: a piece is whole labels, and the slot says where the next one starts */
    const size_t first_label_len = strlen((def->fields[0].label != NULL) ? def->fields[0].label : "") + 1u;
    slot = 0;
    const size_t tight = iotdata_node_variant_encode_labels(def, &slot, nm, first_label_len);
    ASSERT_EQ(tight, first_label_len, "the first label alone still encodes");
    ASSERT_TRUE(iotdata_node_variant_name_at(nm, tight, 1) == NULL, "and the rest are not in this piece");
    ASSERT_EQ(slot, 1, "but the caller is told that they are still to come");
    const size_t rest = iotdata_node_variant_encode_labels(def, &slot, nm, sizeof(nm));
    ASSERT_EQ(tight + rest, nlen, "and the two pieces are the whole list, with nothing between them");
    ASSERT_TRUE(strcmp(iotdata_node_variant_name_at(nm, rest, 0), def->fields[1].label ? def->fields[1].label : "") == 0, "the second beginning with slot 1");
    slot = 0;
    ASSERT_EQ(iotdata_node_variant_encode_labels(def, &slot, nm, 0), 0, "no room at all is no value");
    ASSERT_EQ(slot, 0, "and no progress");

    /* NAME: the variant's own, on a key of its own, which is the cheap question LABELS used to
       make expensive */
    const size_t onlen = iotdata_node_variant_encode_name(def, nm, sizeof(nm));
    ASSERT_TRUE(onlen > 0, "the variant name encodes");
    const char *const vname = iotdata_node_variant_name_at(nm, onlen, 0);
    ASSERT_TRUE(vname != NULL && strcmp(vname, def->name ? def->name : "") == 0, "and reads back as itself");
    ASSERT_EQ(onlen, strlen(def->name ? def->name : "") + 1u, "NUL-terminated, so a decoder can use it in place");
    ASSERT_TRUE(iotdata_node_variant_name_at(nm, onlen, 1) == NULL, "and there is exactly one of them");
    ASSERT_EQ(iotdata_node_variant_encode_name(def, nm, 0), 0, "no room, no name");

    /* the implementer's half is not a usable id for a compiled-in field */
    ASSERT_EQ(iotdata_node_variant_field_id((iotdata_field_type_t)IOTDATA_NODE_VARIANT_FIELD_PROPRIETARY), IOTDATA_NODE_VARIANT_FIELD_NONE, "proprietary ids are not minted here");
    PASS();
}

/* The three header fields each reserve their all-ones value, so the helpers that produce a station
   id or advance a sequence must never land on one. */
static void test_node_reserved_header_values(void) {
    TEST("Reserved header values");

    ASSERT_EQ(IOTDATA_STATION_BROADCAST, IOTDATA_STATION_MAX, "broadcast is all-ones station");
    ASSERT_EQ(IOTDATA_SEQUENCE_DOWN, IOTDATA_SEQUENCE_MAX, "down is all-ones sequence");
    ASSERT_EQ(IOTDATA_VARIANT_MESH, IOTDATA_VARIANT_RESERVED, "mesh is all-ones variant");

    /* no device id maps onto 0 or the broadcast id */
    for (uint32_t id = 0; id < 9000; id++) {
        const uint16_t s = iotdata_station_from_id(id);
        ASSERT_TRUE(s != 0 && s != IOTDATA_STATION_BROADCAST, "station id is assignable");
    }
    ASSERT_EQ(iotdata_station_from_id(IOTDATA_STATION_ASSIGNABLE_MAX - 1), IOTDATA_STATION_ASSIGNABLE_MAX, "top assignable id reachable");

    /* an id that arrives rather than being derived is checked, not trusted */
    ASSERT_TRUE(!iotdata_station_is_assignable(0), "0 is not a station");
    ASSERT_TRUE(!iotdata_station_is_assignable(IOTDATA_STATION_BROADCAST), "broadcast is not assignable");
    ASSERT_TRUE(iotdata_station_is_assignable(1), "1 is");
    ASSERT_TRUE(iotdata_station_is_assignable(IOTDATA_STATION_ASSIGNABLE_MAX), "and so is the top one");

    /* the sequence wraps past the reserved value rather than onto it */
    ASSERT_EQ(iotdata_sequence_next(0), 1, "ordinary increment");
    ASSERT_EQ(iotdata_sequence_next(IOTDATA_SEQUENCE_ASSIGNABLE_MAX - 1), IOTDATA_SEQUENCE_ASSIGNABLE_MAX, "up to the last usable");
    ASSERT_EQ(iotdata_sequence_next(IOTDATA_SEQUENCE_ASSIGNABLE_MAX), 0, "then wraps, skipping down");
    ASSERT_EQ(iotdata_sequence_next(IOTDATA_SEQUENCE_DOWN), 0, "and recovers if it ever holds one");
    PASS();
}

/* =========================================================================
 * Section 7: JSON round-trip
 * =========================================================================*/

static void test_json_round_trip_complete(void) {
    TEST("JSON round-trip (complete variant)");
    begin(0, 10, 999);

    ASSERT_OK(iotdata_encode_battery(&enc, 80, true), "bat");
    ASSERT_OK(iotdata_encode_link(&enc, -80, 0.0f), "link");
    ASSERT_OK(iotdata_encode_environment(&enc, 20.0f, 1013, 50), "env");
    ASSERT_OK(iotdata_encode_wind(&enc, 8.0f, 225, 12.0f), "wind");
    ASSERT_OK(iotdata_encode_rain(&enc, 5, 20), "rain");
    ASSERT_OK(iotdata_encode_solar(&enc, 300, 5), "solar");
    ASSERT_OK(iotdata_encode_clouds(&enc, 4), "cloud");
    ASSERT_OK(iotdata_encode_air_quality_index(&enc, 75), "aqi");
    uint16_t pm[4] = { 50, 120, 80, 200 };
    ASSERT_OK(iotdata_encode_air_quality_pm(&enc, 0x0F, pm), "pm");
    uint16_t gas[8] = { 200, 100, 5000, 500, 250, 100, 0, 0 };
    ASSERT_OK(iotdata_encode_air_quality_gas(&enc, 0x3F, gas), "gas");
    ASSERT_OK(iotdata_encode_radiation(&enc, 100, 0.50f), "rad");
    ASSERT_OK(iotdata_encode_depth(&enc, 250), "depth");
    ASSERT_OK(iotdata_encode_position(&enc, 51.5, -0.1), "pos");
    ASSERT_OK(iotdata_encode_datetime(&enc, 86400), "dt");
    ASSERT_OK(iotdata_encode_flags(&enc, 0x42), "flags");
    finish();

    /* Binary → JSON */
    char *json = NULL;
    iotdata_decode_to_json_scratch_t dec_scratch;
    ASSERT_OK(iotdata_decode_to_json(pkt, pkt_len, &json, &dec_scratch), "to_json");

    /* JSON → binary */
    uint8_t pkt2[256];
    size_t len2;
    iotdata_encode_from_json_scratch_t enc_scratch;
    ASSERT_OK(iotdata_encode_from_json(json, pkt2, sizeof(pkt2), &len2, &enc_scratch), "from_json");
    free(json);

    ASSERT_EQ(pkt_len, len2, "len match");
    ASSERT_EQ(memcmp(pkt, pkt2, pkt_len), 0, "bytes match");
    PASS();
}

static void test_json_round_trip_with_tlv(void) {
    TEST("JSON round-trip with TLV");
    begin(0, 5, 100);

    ASSERT_OK(iotdata_encode_battery(&enc, 60, false), "bat");

    /* Add a raw TLV and a string TLV */
    uint8_t raw[] = { 0xDE, 0xAD };
    ASSERT_OK(iotdata_encode_tlv(&enc, 0x20, raw, 2), "tlv raw");
    ASSERT_OK(iotdata_encode_tlv_string(&enc, 0x21, "hello world"), "tlv str");

    /* and a third, to exercise the multi-TLV JSON path */
    ASSERT_OK(iotdata_encode_tlv_string(&enc, 0x22, "test note"), "tlv str2");

    finish();

    /* Binary → JSON */
    char *json = NULL;
    iotdata_decode_to_json_scratch_t dec_scratch;
    ASSERT_OK(iotdata_decode_to_json(pkt, pkt_len, &json, &dec_scratch), "to_json");

    /* JSON → binary (zero scratch: iotdata_encode_begin does not reset tlv_count) */
    uint8_t pkt2[256];
    size_t len2;
    iotdata_encode_from_json_scratch_t enc_scratch;
    ASSERT_OK(iotdata_encode_from_json(json, pkt2, sizeof(pkt2), &len2, &enc_scratch), "from_json");
    free(json);

    /* Decode round-tripped packet and verify TLVs */
    ASSERT_OK(iotdata_decode(pkt2, len2, &dec), "decode2");
    ASSERT_EQ(dec.tlv_count, 3, "tlv count");
    ASSERT_EQ(dec.tlv[0].type, 0x20, "t0 type");
    ASSERT_EQ(dec.tlv[0].format, IOTDATA_TLV_FMT_RAW, "t0 fmt");
    ASSERT_EQ(dec.tlv[1].type, 0x21, "t1 type");
    ASSERT_EQ(dec.tlv[1].format, IOTDATA_TLV_FMT_STRING, "t1 fmt");
    ASSERT_EQ(strcmp(dec.tlv[1].str, "hello world"), 0, "t1 str");
    ASSERT_EQ(dec.tlv[2].type, 0x22, "t2 type");
    PASS();
}

static void test_json_round_trip_standalone(void) {
    TEST("JSON round-trip (standalone variant)");
    begin(1, 20, 400);

    ASSERT_OK(iotdata_encode_battery(&enc, 90, true), "bat");
    ASSERT_OK(iotdata_encode_temperature(&enc, -10.0f), "temp");
    ASSERT_OK(iotdata_encode_pressure(&enc, 950), "pres");
    ASSERT_OK(iotdata_encode_humidity(&enc, 80), "hum");
    ASSERT_OK(iotdata_encode_wind_speed(&enc, 15.0f), "wspd");
    ASSERT_OK(iotdata_encode_wind_direction(&enc, 270), "wdir");
    ASSERT_OK(iotdata_encode_wind_gust(&enc, 25.0f), "wgust");
    ASSERT_OK(iotdata_encode_rain_rate(&enc, 20), "rrate");
    ASSERT_OK(iotdata_encode_rain_size(&enc, 8), "rsize");
    ASSERT_OK(iotdata_encode_radiation_cpm(&enc, 200), "cpm");
    ASSERT_OK(iotdata_encode_radiation_dose(&enc, 1.50f), "dose");
    ASSERT_OK(iotdata_encode_depth(&enc, 500), "depth");
    ASSERT_OK(iotdata_encode_position(&enc, 35.6762, 139.6503), "pos");
    ASSERT_OK(iotdata_encode_datetime(&enc, 43200), "dt");
    ASSERT_OK(iotdata_encode_flags(&enc, 0xAA), "flags");
    finish();

    char *json = NULL;
    iotdata_decode_to_json_scratch_t dec_scratch;
    ASSERT_OK(iotdata_decode_to_json(pkt, pkt_len, &json, &dec_scratch), "to_json");

    uint8_t pkt2[256];
    size_t len2;
    iotdata_encode_from_json_scratch_t enc_scratch;
    ASSERT_OK(iotdata_encode_from_json(json, pkt2, sizeof(pkt2), &len2, &enc_scratch), "from_json");
    free(json);

    ASSERT_EQ(pkt_len, len2, "len match");
    ASSERT_EQ(memcmp(pkt, pkt2, pkt_len), 0, "bytes match");
    PASS();
}

/* =========================================================================
 * Section 8: Decode error paths
 * =========================================================================*/

static void test_decode_short(void) {
    TEST("Decode short buffer");

    uint8_t short_buf[] = { 0x00, 0x00, 0x00 };
    ASSERT_ERR(iotdata_decode(short_buf, 3, &dec), IOTDATA_ERR_DECODE_SHORT, "short");
    PASS();
}

static void test_decode_truncated(void) {
    TEST("Decode truncated (field data missing)");

    /* Encode a packet with battery, then truncate to header+pres0 only */
    begin(0, 1, 1);
    ASSERT_OK(iotdata_encode_battery(&enc, 50, false), "bat");
    finish();

    /* Full packet is 6 bytes; truncate to 5 (header + pres0, no field data).

       ALL-OR-NOTHING IS MODE-SPECIFIC -- there is no CRC at this layer. The deferred mode unpacks
       every field inside iotdata_decode and so refuses the packet there; an ORDERED build leaves
       the fields on the wire, accepts the packet, and the field that runs off the end reports it.
       Neither will hand over a value that was never there. */
    iotdata_status_t rc = iotdata_decode(pkt, 5, &dec);
    if (rc == IOTDATA_OK) {
        uint8_t level_percent = 0;
        rewind_dec();
        rc = iotdata_decode_battery(&dec, &level_percent, NULL);
    }
    ASSERT_ERR(rc, IOTDATA_ERR_DECODE_TRUNCATED, "truncated");
    PASS();
}

static void test_decode_reserved_variant(void) {
    TEST("Decode reserved variant (15)");

    /* Manually construct: variant=15, station=0, seq=0, pres0=0 */
    uint8_t bad[] = { 0xF0, 0x00, 0x00, 0x00, 0x00 };
    ASSERT_ERR(iotdata_decode(bad, 5, &dec), IOTDATA_ERR_DECODE_VARIANT, "reserved");
    PASS();
}

/* =========================================================================
 * Section 9: Dump and print
 * =========================================================================*/

static void test_dump_complete_variant(void) {
    TEST("Dump complete variant");
    begin(0, 5, 42);

    ASSERT_OK(iotdata_encode_battery(&enc, 90, false), "bat");
    uint16_t pm[4] = { 100, 200, 150, 300 };
    ASSERT_OK(iotdata_encode_air_quality_pm(&enc, 0x0F, pm), "pm");
    ASSERT_OK(iotdata_encode_depth(&enc, 300), "depth");
    finish();

    char str[8192];
    iotdata_dump_t dump;
    ASSERT_OK(iotdata_dump_to_string(&dump, pkt, pkt_len, str, sizeof(str), true), "dump");
    if (!strstr(str, "variant")) {
        FAIL("missing variant");
        return;
    }
    if (!strstr(str, "battery")) {
        FAIL("missing battery");
        return;
    }
    PASS();
}

static void test_print_complete_variant(void) {
    TEST("Print complete variant");
    begin(0, 7, 100);

    ASSERT_OK(iotdata_encode_battery(&enc, 60, true), "bat");
    ASSERT_OK(iotdata_encode_environment(&enc, 15.0f, 1000, 70), "env");
    ASSERT_OK(iotdata_encode_depth(&enc, 200), "depth");
    finish();

    char str[8192];
    iotdata_print_scratch_t print_scratch;
    ASSERT_OK(iotdata_print_to_string(pkt, pkt_len, str, sizeof(str), &print_scratch), "print");
    if (!strstr(str, "complete")) {
        FAIL("missing variant name");
        return;
    }
    PASS();
}

/* =========================================================================
 * Section 10: Image compression utilities
 * =========================================================================*/

static void test_image_rle_round_trip(void) {
    TEST("Image RLE compress/decompress");

    /* 128 bilevel pixels: 64 white + 64 black */
    uint8_t pixels[16] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };

    uint8_t compressed[64];
    size_t comp_len = iotdata_image_rle_compress(pixels, 128, 1, compressed, sizeof(compressed));
    if (comp_len == 0) {
        FAIL("compress failed");
        return;
    }

    uint8_t decompressed[16] = { 0x42 };
    size_t decomp_len = iotdata_image_rle_decompress(compressed, comp_len, 1, decompressed, sizeof(decompressed));
    if (decomp_len == 0) {
        FAIL("decompress failed");
        return;
    }

    ASSERT_EQ(memcmp(pixels, decompressed, 16), 0, "round-trip");
    PASS();
}

static void test_image_heatshrink_round_trip(void) {
    TEST("Image heatshrink compress/decompress");

    /* Repetitive pattern: 64 bytes of repeating 0,1,2,3 */
    uint8_t raw[64];
    for (int i = 0; i < 64; i++)
        raw[i] = (uint8_t)(i & 3);

    uint8_t compressed[128];
    size_t comp_len = iotdata_image_hs_compress(raw, 64, compressed, sizeof(compressed));
    if (comp_len == 0) {
        FAIL("compress failed");
        return;
    }

    uint8_t decompressed[64] = { 0xFF };
    size_t decomp_len = iotdata_image_hs_decompress(compressed, comp_len, decompressed, sizeof(decompressed));
    if (decomp_len == 0) {
        FAIL("decompress failed");
        return;
    }

    ASSERT_EQ(memcmp(raw, decompressed, 64), 0, "round-trip");
    PASS();
}

/* =========================================================================
 * Main
 * =========================================================================*/

int main(void) {
    printf("\n=== iotdata — comprehensive test suite ===\n\n");

    printf("--- Section 1: Field round-trips (new types) ---\n");
    test_aq_pm_round_trip();
    test_aq_pm_partial();
    test_aq_gas_round_trip();
    test_depth_round_trip();
    test_image_round_trip();

    printf("\n--- Section 2: Full variant tests ---\n");
    test_complete_variant_all_fields();
    test_standalone_variant_all_fields();
    test_encode_clears_unused_tail_bits();

    printf("\n--- Section 3: Boundary values ---\n");
    test_aq_pm_boundaries();
    test_aq_gas_boundaries();
    test_depth_boundaries();
    test_image_flags_combinations();

    printf("\n--- Section 4: Error conditions ---\n");
    test_aq_pm_errors();
    test_aq_gas_errors();
    test_image_errors();
    test_tlv_errors();
    test_encode_buffer_overflow();

    printf("\n--- Section 5: Peek ---\n");
    test_peek_basic();
    test_peek_null_params();
    test_peek_short_buffer();
    test_peek_reserved_variant();

    printf("\n--- Section 6: TLV typed helpers ---\n");
    test_tlv_multiple();
    test_kv_raw_round_trip();
    test_kv_raw_nested();
    test_kv_raw_in_parts();
    test_kv_raw_robustness();
    test_kv_raw_in_tlv();
    test_kv_string_round_trip();
    test_tlv_leads_the_payload();
    test_tlv_string_leaves_the_fields_unaligned();
    test_node_definitions();
    test_node_receive_window();
    test_node_receive_kinds();
    test_node_receive_types();
    test_node_receive_delay();
    test_node_status_tlv();
    test_node_receive_tlv();
    test_node_content_manifest();
    test_node_diagnostics_sync();
    test_node_diagnostics_fetch();
    test_node_diagnostics_clear_dump();
    test_node_diagnostics_record_number();
    test_node_content_manifest_refusals();
    test_node_content_ranges();
    test_node_content_chunks();
    test_node_content_inventory();
    test_node_content_inventory_manifests();
    test_node_content_inventory_selection();
    test_node_content_encoding();
    test_node_variant_tlv();
    test_node_reserved_header_values();

    printf("\n--- Section 7: JSON round-trip ---\n");
    test_json_round_trip_complete();
    test_json_round_trip_with_tlv();
    test_json_round_trip_standalone();

    printf("\n--- Section 8: Decode error paths ---\n");
    test_decode_short();
    test_decode_truncated();
    test_decode_reserved_variant();

    printf("\n--- Section 9: Dump and print ---\n");
    test_dump_complete_variant();
    test_print_complete_variant();

    printf("\n--- Section 10: Image compression ---\n");
    test_image_rle_round_trip();
    test_image_heatshrink_round_trip();

    printf("\n--- Results: %d/%d passed", tests_passed, tests_run);
    if (tests_failed > 0)
        printf(", %d FAILED", tests_failed);
    printf(" ---\n\n");

    return tests_failed > 0 ? 1 : 0;
}
