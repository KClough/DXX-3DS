/*
 *
 * Header for escort.c
 *
 */

#ifndef _ESCORT_H
#define _ESCORT_H
#define GUIDEBOT_NAME_LEN 9
extern void change_guidebot_name(void);
extern void do_escort_menu(void);
extern void detect_escort_goal_accomplished(int index);
extern void set_escort_special_goal(int key);
#ifdef __3DS__
// Bottom-screen touch panel (panel3ds.c): the escort menu's commands as calls.
extern void escort_command_3ds(int n);		// 0 next goal ... 9 find the exit
extern void escort_toggle_messages_3ds(void);
extern int escort_command_index_3ds(void);
extern int escort_messages_suppressed_3ds(void);
#endif
#endif // _ESCORT_H
