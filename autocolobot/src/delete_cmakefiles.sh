#!/bin/sh

for I in `find . |  grep CMakeFiles`; do rm -rf $I; done
for I in `find . |  grep Makefile`; do rm -rf $I; done
for I in `find . |  grep cmake_install.cmake`; do rm -rf $I; done

rm -rf CMakeCache.txt
rm -rf cmake_install.cmake
rm -rf install_manifest.txt
rm -rf CPackConfig.cmake
rm -rf CPackSourceConfig.cmake
rm -rf src/common/config.h
