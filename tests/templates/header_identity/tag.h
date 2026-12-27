#pragma once
namespace { struct Tag {}; int local; }
template<class T> int tick() { static int n; return ++n; }
