add_executable(crontavious_tests
        jobs/schedule_test.cpp
        config/parser_test.cpp
)

target_link_libraries(crontavious_tests PRIVATE
        crontavious_jobs
        crontavious_config
        Catch2::Catch2WithMain
)

include(Catch)
# A fixed time zone with daylight saving, so those tests mean the same thing on
# every machine.
catch_discover_tests(crontavious_tests PROPERTIES ENVIRONMENT "TZ=EST5EDT")
