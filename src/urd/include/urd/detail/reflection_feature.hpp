#pragma once

#if defined(__cpp_impl_reflection) && __cpp_impl_reflection >= 202506L
#define urd_has_reflection 1
#elif defined(__has_feature)
#if __has_feature(reflection)
#define urd_has_reflection 1
#endif
#endif

#ifndef urd_has_reflection
#define urd_has_reflection 0
#endif
