#pragma once
template<class T> static constexpr decltype(sizeof(T)) storage = sizeof(T);
