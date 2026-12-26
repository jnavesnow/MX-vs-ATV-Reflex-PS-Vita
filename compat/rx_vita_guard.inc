/* Session fault guard for the Vita: newlib has no sigaction / sigsetjmp, and the OS does not deliver CPU faults as signals.
 * The core's own stops (rx_stop_hook: unported function) still return an error to the caller; a memory fault ends the app. */
static _Thread_local jmp_buf* t_guard_env;

static void guard_stop(void) {
    if (t_guard_env) { jmp_buf* env = t_guard_env; t_guard_env = NULL; longjmp(*env, SIGABRT); }
}

static int run_guarded(void (*fn)(void*), void* arg, char* captured, size_t captured_size) {
    jmp_buf env;
    const rx_addr sp = rx_sp();
    int sig;
    rx_stop_hook = guard_stop;
    rx_stop_note[0] = 0;
    if ((sig = setjmp(env)) == 0) {
        t_guard_env = &env;
        fn(arg);
    }
    t_guard_env = NULL;
    if (sig) rx_set_sp(sp);
    if (captured && captured_size) snprintf(captured, captured_size, "%s", rx_stop_note);
    return sig;
}
