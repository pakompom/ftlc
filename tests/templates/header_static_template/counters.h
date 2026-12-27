#pragma once
template<class T> static int local(T) { static int n; return ++n; }
template<class T> int shared(T) { static int n; return ++n; }
