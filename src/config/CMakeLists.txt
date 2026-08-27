add_library(crontavious_config STATIC
        parser.cpp
)

target_include_directories(crontavious_config PUBLIC
        ${CMAKE_SOURCE_DIR}/include
)

target_link_libraries(crontavious_config PUBLIC
        crontavious_jobs
)

target_compile_features(crontavious_config PUBLIC cxx_std_23)
