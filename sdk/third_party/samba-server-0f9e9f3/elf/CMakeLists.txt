cmake_minimum_required(VERSION 3.16)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
# This project only supplies the SDK configuration and compile database.
# tools/build-elf.py compiles/links the loadable PIE, not a flashable app.
project(smb-module)
