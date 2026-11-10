/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef A7M5_CP_DISPLAY_ROUTE_H
#define A7M5_CP_DISPLAY_ROUTE_H
#define CP_DISPLAY_DISABLED "disabled"
#define CP_DISPLAY_PROFILE "display-control-ui-v1"
#define CP_DISPLAY_QID 0x92840747u
struct cp_state;
struct cp_ops;
int cp_display_profile_valid(const char *);
int cp_display_bind(struct cp_state *,const char *);
int cp_display_routed(const struct cp_state *,cp_u32);
int cp_display_route(const struct cp_state *,int,cp_u32,void *,const struct cp_ops *,void *);
#endif
