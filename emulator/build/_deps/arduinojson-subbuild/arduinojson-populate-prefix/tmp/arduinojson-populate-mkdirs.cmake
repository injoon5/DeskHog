# Distributed under the OSI-approved BSD 3-Clause License.  See accompanying
# file LICENSE.rst or https://cmake.org/licensing for details.

cmake_minimum_required(VERSION ${CMAKE_VERSION}) # this file comes with cmake

# If CMAKE_DISABLE_SOURCE_CHANGES is set to true and the source directory is an
# existing directory in our source tree, calling file(MAKE_DIRECTORY) on it
# would cause a fatal error, even though it would be a no-op.
if(NOT EXISTS "/Users/injoonoh/Desktop/DeskHog/emulator/build/_deps/arduinojson-src")
  file(MAKE_DIRECTORY "/Users/injoonoh/Desktop/DeskHog/emulator/build/_deps/arduinojson-src")
endif()
file(MAKE_DIRECTORY
  "/Users/injoonoh/Desktop/DeskHog/emulator/build/_deps/arduinojson-build"
  "/Users/injoonoh/Desktop/DeskHog/emulator/build/_deps/arduinojson-subbuild/arduinojson-populate-prefix"
  "/Users/injoonoh/Desktop/DeskHog/emulator/build/_deps/arduinojson-subbuild/arduinojson-populate-prefix/tmp"
  "/Users/injoonoh/Desktop/DeskHog/emulator/build/_deps/arduinojson-subbuild/arduinojson-populate-prefix/src/arduinojson-populate-stamp"
  "/Users/injoonoh/Desktop/DeskHog/emulator/build/_deps/arduinojson-subbuild/arduinojson-populate-prefix/src"
  "/Users/injoonoh/Desktop/DeskHog/emulator/build/_deps/arduinojson-subbuild/arduinojson-populate-prefix/src/arduinojson-populate-stamp"
)

set(configSubDirs )
foreach(subDir IN LISTS configSubDirs)
    file(MAKE_DIRECTORY "/Users/injoonoh/Desktop/DeskHog/emulator/build/_deps/arduinojson-subbuild/arduinojson-populate-prefix/src/arduinojson-populate-stamp/${subDir}")
endforeach()
if(cfgdir)
  file(MAKE_DIRECTORY "/Users/injoonoh/Desktop/DeskHog/emulator/build/_deps/arduinojson-subbuild/arduinojson-populate-prefix/src/arduinojson-populate-stamp${cfgdir}") # cfgdir has leading slash
endif()
