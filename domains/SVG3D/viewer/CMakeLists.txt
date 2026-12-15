cmake_minimum_required(VERSION 3.10)
project(asx_viewer)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Define UNICODE for wide-char Windows API
add_definitions(-DUNICODE -D_UNICODE)

# Source files
set(SOURCES
    main.cpp
)

# Create executable
add_executable(asx_viewer WIN32 ${SOURCES})

# Use local include directory (for WebView2.h stub)
target_include_directories(asx_viewer PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

# Link Windows libraries
target_link_libraries(asx_viewer PRIVATE
    kernel32
    user32
    gdi32
    winspool
    comdlg32
    advapi32
    shell32
    ole32
    oleaut32
    uuid
    odbc32
    odbccp32
)

# Set output directory
set_target_properties(asx_viewer PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/Debug"
)

# Use local include directory (for WebView2.h stub)
target_include_directories(asx_viewer PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

# Link Windows libraries
target_link_libraries(asx_viewer PRIVATE
    kernel32
    user32
    gdi32
    winspool
    comdlg32
    advapi32
    shell32
    ole32
    oleaut32
    uuid
    odbc32
    odbccp32
)

# Set output directory
set_target_properties(asx_viewer PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/Debug"
)

# Link Windows libraries
target_link_libraries(asx_viewer PRIVATE
    kernel32
    user32
    gdi32
    winspool
    comdlg32
    advapi32
    shell32
    ole32
    oleaut32
    uuid
    odbc32
    odbccp32
)

# Set output directory
set_target_properties(asx_viewer PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

# Copy index.html and runtime to output
add_custom_command(TARGET asx_viewer POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy
        "${CMAKE_SOURCE_DIR}/index.html"
        "$<CONFIG>" BUILD_DIR}/bin/index.html
    COMMENT "Copying index.html"
)

# ===== Phase 6A: ISA ↔ XVM Mapper =====

# ISA to XVM mapper library
set(MAPPER_SOURCES
    isa_to_xvm_mapper.cpp
    isa_to_xvm_mapper.h
)

add_library(isa_xvm_mapper STATIC ${MAPPER_SOURCES})
target_include_directories(isa_xvm_mapper PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
set_target_properties(isa_xvm_mapper PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
)

# Round-trip test executable
add_executable(round_trip_test round_trip_test.cpp)
target_include_directories(round_trip_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(round_trip_test PRIVATE isa_xvm_mapper)
set_target_properties(round_trip_test PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
)
