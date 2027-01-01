#pragma once

#include <string>

namespace forge {

std::string transform_python2to3(std::string text);
std::string transform_js_to_ts(const std::string& text);
std::string transform_php7_to_8(std::string text);
std::string transform_java_to_kotlin(const std::string& text, bool& complete);
std::string transform_angularjs_to_angular(const std::string& text, const std::string& name);

}  // namespace forge
