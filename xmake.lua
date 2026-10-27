-- BASE SETTINGS 

set_project("arg_parse_cpp")
add_rules("mode.debug", "mode.release")
set_xmakever("2.8.9")
set_encodings("utf-8")
set_languages("c++23", "c99")
set_allowedplats("windows")
set_allowedarchs("x64")
set_toolchains("llvm")
set_toolset("cc", "clang")
set_toolset("cxx", "clang++")

includes("arg_parse_cpp")
includes("archive")
includes("main_ar")
includes("main_arls")
includes("main_arstat")
