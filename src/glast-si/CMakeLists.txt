cmake_minimum_required(VERSION 3.20)
project(GlastSi LANGUAGES CXX)
include(../ArtemisUserLibrary.cmake)
# Keep the same source selection as the original Makefile.
add_artemis_user_library(SSD
  TCatCribSSDPadConditionProcessor.cc
  TCatCribSSDPositionConditionProcessor.cc
  TCribSSDPulseFinder.cc
  TCatCribSSDMappingProcessor.cc
  TCatCribSSDPadArray.cc
  TCatCribSSDPad.cc
  TCatmEnergyCorrectionInMaterial.cc)
