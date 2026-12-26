/* A saved replay to the computer where replay-app/ runs, over the local network (its app.py has the other end). A thread of its own does it; everything here returns at once. */
#pragma once
enum { SEND_NONE, SEND_LOOKING, SEND_GOING, SEND_DONE, SEND_FAILED };
int send_replay(const char* dir, const char* path, const char* name); /* dir: pc.txt there may hold the computer's address, for a network that does not pass the question on. 0: one is still on its way */
int send_state(char* text, int n);  /* what to show */
void send_forget(void);             /* the page is left, or its text has been read; one on its way goes on */
