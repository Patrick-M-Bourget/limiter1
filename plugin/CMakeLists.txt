# Keep host identity stable across releases.
plugkit_add_effect(limiter1
    PRODUCT_NAME "limiter1"
    COMPANY_NAME "Patrick Bourget"
    BUNDLE_ID "com.pbourget.limiter1"
    PLUGIN_MANUFACTURER_CODE Pmbg
    PLUGIN_CODE Lm01
    UI_MODULE limiter
    LTO "${LIMITER1_LTO}"
    STRIP "${LIMITER1_STRIP}")
