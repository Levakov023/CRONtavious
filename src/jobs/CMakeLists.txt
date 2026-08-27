add_library(crontavious_jobs STATIC
        schedule.cpp
)

target_include_directories(crontavious_jobs PUBLIC
        ${CMAKE_SOURCE_DIR}/include
)

target_compile_features(crontavious_jobs PUBLIC cxx_std_23)
