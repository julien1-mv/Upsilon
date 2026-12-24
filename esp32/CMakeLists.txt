# Calculatrice IA — Upsilon sur ESP32-S3
# 1) make PLATFORM=simulator TARGET=esp32 libepsilon.a   (à la racine du dépôt)
# 2) idf.py build                                         (dans ce dossier)
cmake_minimum_required(VERSION 3.16)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(upsilon_esp32)
