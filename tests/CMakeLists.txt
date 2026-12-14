cmake_minimum_required(VERSION 3.16)

project(asteroid-settings-tests LANGUAGES CXX)

find_package(Qt6 REQUIRED COMPONENTS Core DBus Test)

set(CMAKE_AUTOMOC ON)
enable_testing()

set(SETTINGS_SRC ${CMAKE_CURRENT_SOURCE_DIR}/../src)

add_executable(tst_bluetoothdevicemodel
	tst_bluetoothdevicemodel.cpp
	mockbluez.cpp
	mockbluez.h
	${SETTINGS_SRC}/bluetoothdevicemodel.cpp
	${SETTINGS_SRC}/bluetoothdevicemodel.h
)
target_include_directories(tst_bluetoothdevicemodel PRIVATE ${SETTINGS_SRC})
target_link_libraries(tst_bluetoothdevicemodel PRIVATE Qt::Core Qt::DBus Qt::Test)

add_test(NAME tst_bluetoothdevicemodel COMMAND tst_bluetoothdevicemodel)
