include(FetchContent)
# Set FETCHCONTENT_SOURCE_DIR_LOCUS_SDK to an absolute LOCUS checkout for local development.
FetchContent_Declare(locus_sdk
    GIT_REPOSITORY https://github.com/vaphe1ka/LOCUS.git
    GIT_TAG 792bd69c609f7f7d3966ea96cfed70fb0d979f1a
    SOURCE_SUBDIR sdk)
set(LOCUS_SDK_OSU_SOURCE ON)
set(LOCUS_SDK_MEDIA ON)
FetchContent_MakeAvailable(locus_sdk)
