/* weather's surf: modules/surf as it is, in a file of its own here so its statics keep to
 * themselves, its descriptor under another name (weather.c runs it). SPDX-License-Identifier: MIT */
#undef module_desc
#define module_desc weather_surf_desc
#include "../surf/surf.c"
