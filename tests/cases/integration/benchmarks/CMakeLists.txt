panda_add_test(panda_integration_benchmark_report integration
    SOURCES ReportFileOutput.cpp
            "${PROJECT_SOURCE_DIR}/benchmarks/src/Report.cpp"
            "${PROJECT_SOURCE_DIR}/benchmarks/src/Statistics.cpp"
    INCLUDE_DIRECTORIES "${PROJECT_SOURCE_DIR}/benchmarks/src"
    LIBRARIES nlohmann_json::nlohmann_json Panda::Panda)
