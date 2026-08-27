add_executable(crontavious_tests
        jobs/schedule_test.cpp
)

target_link_libraries(crontavious_tests PRIVATE
        crontavious_jobs
        Catch2::Catch2WithMain
)

include(Catch)
catch_discover_tests(crontavious_tests)
