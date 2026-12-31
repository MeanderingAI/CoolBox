#pragma once

#include <vector>

template<typename V>
using v = std::vector<V>;

#include "b.cc"
#include "uni.cc"
#include "to.cc"
#include "m.cc"
#include "acl.cc"
#include "sh.cc"

template<typename I>
using standard_puts = M<I>;