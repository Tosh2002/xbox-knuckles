cmake_minimum_required(VERSION 3.16)
project(xbox_knuckles_driver)
set(CMAKE_CXX_STANDARD 17)

# Path to the OpenVR SDK root (the folder that contains headers/ and lib/).
# Download from https://github.com/ValveSoftware/openvr
# Pass when configuring: cmake -DOPENVR_SDK_PATH=C:/openvr -B build -A x64
set(OPENVR_SDK_PATH "" CACHE PATH "Root of the OpenVR SDK")
if(NOT OPENVR_SDK_PATH)
    message(FATAL_ERROR
        "OPENVR_SDK_PATH is not set.\n"
        "Run: cmake -DOPENVR_SDK_PATH=C:/openvr -B build -A x64")
endif()

add_library(driver_xbox_knuckles SHARED
    src/driver_factory.cpp
    src/provider.cpp
    src/controller_device.cpp
)

target_include_directories(driver_xbox_knuckles PRIVATE
    ${OPENVR_SDK_PATH}/headers
    src/
)

target_link_libraries(driver_xbox_knuckles PRIVATE xinput.lib)

# SteamVR requires the DLL to have no lib prefix
set_target_properties(driver_xbox_knuckles PROPERTIES PREFIX "")
