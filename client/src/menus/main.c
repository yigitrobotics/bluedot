#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <termios.h>
#include "tui.h"
#include "client.h"

#define PROMPT_ROW   15
#define PROMPT_COL   10
#define MAX_INPUT    35

#define MSG_TOP       5
#define MSG_LINES     8
#define MSG_COL       5 
#define MSG_W        44  

static struct termios orig_term;
static char msgs[MSG_LINES][MSG_W + 1];
static int  nmsg = 0;

static void restore_terminal(void)
{
    tcsetattr(STDIN_FILENO, TCSAFLUSH, &orig_term);
    printf("\033[?25h\033[2J\033[H"); 
    fflush(stdout);
}

static void raw_mode(void)
{
    struct termios t;
    tcgetattr(STDIN_FILENO, &orig_term);
    atexit(restore_terminal);
    t = orig_term;
    t.c_lflag &= ~(ECHO | ICANON | ISIG);  
    t.c_cc[VMIN]  = 1;
    t.c_cc[VTIME] = 0;
    tcsetattr(STDIN_FILENO, TCSAFLUSH, &t);
}
static void goto_xy(int row, int col)
{
    printf("\033[%d;%dH", row, col);
}

static void draw_frame(void)
{
    printf("\033[2J\033[H");

    printf("       ┌────────────────┬───────────────────┐\n");
    printf("       │  Bluedot:chat  │ STATUS: * ACTIVE  │\n");
    printf("       └────────────────┴───────────────────┘\n");

    goto_xy(PROMPT_ROW - 1, 1);
    printf("┌───────────────────────────────────────────┬────────┐\n");
    printf("│ PROMT:                                    │ ENTER  │\n");
    printf("└───────────────────────────────────────────┴────────┘\n");
}

static void draw_messages(void)
{
    for (int i = 0; i < MSG_LINES; i++) {
        goto_xy(MSG_TOP + i, 1);
        printf("\033[2K");                   
        if (i < nmsg) {
            goto_xy(MSG_TOP + i, MSG_COL);
            printf("%s", msgs[i]);
        }
    }
}

static void add_msg(const char *text)
{
    if (nmsg == MSG_LINES) {                  
        memmove(msgs[0], msgs[1], (MSG_LINES - 1) * (MSG_W + 1));
        nmsg--;
    }
    strncpy(msgs[nmsg], text, MSG_W);
    msgs[nmsg][MSG_W] = '\0';
    nmsg++;
}

static void draw_prompt(const char *buf)
{
    goto_xy(PROMPT_ROW, PROMPT_COL);
    printf("%-*s", MAX_INPUT, buf);  
    goto_xy(PROMPT_ROW, PROMPT_COL + (int)strlen(buf));
    fflush(stdout);
}

static int handle_command(const char *cmd, struct sockaddr *socket_addr, int fd)
{
    char line[MSG_W + 1];

    if (cmd[0] == '\0')
        return 0;

    snprintf(line, sizeof line, "> %s", cmd);
    add_msg(line);

    if (strcmp(cmd, "conn") == 0) {
        add_msg("Baglaniliyor...");
        connect_server(socket_addr, fd);
    } else if (strcmp(cmd, "crea") == 0) {
        add_msg("Oda olusturuluyor...");
    } else if (strcmp(cmd, "exit") == 0 || strcmp(cmd, "quit") == 0) {
        return 1;                              
    } else {
        add_msg("Bilinmeyen komut.");
    }
    return 0;
}

void main_loop(struct sockaddr *socket_addr, int fd)
{
    char buf[MAX_INPUT + 1] = "";
    int  len = 0;
    unsigned char c;

    raw_mode();
    draw_frame();

    add_msg("WELCOME TO BLUEDOT:CHAT >");
    add_msg("");
    add_msg("type 'conn' to connect");
    add_msg("type 'crea' to create a room");
    draw_messages();
    draw_prompt(buf);

    while (read(STDIN_FILENO, &c, 1) == 1) {
        if (c == 3) {                           /* Ctrl+C */
            break;
        } else if (c == '\r' || c == '\n') {    /* ENTER */
            int quit = handle_command(buf, socket_addr, fd);
            
            buf[0] = '\0';
            len = 0;
            draw_messages();
            draw_prompt(buf);
            if (quit)
                break;
        } else if (c == 127 || c == 8) {        /* Backspace */
            if (len > 0)
                buf[--len] = '\0';
            draw_prompt(buf);
        } else if (c == 27) {                
            struct termios t;
            tcgetattr(STDIN_FILENO, &t);
            t.c_cc[VMIN] = 0;
            t.c_cc[VTIME] = 1;
            tcsetattr(STDIN_FILENO, TCSANOW, &t);
            unsigned char junk[8];
            while (read(STDIN_FILENO, junk, sizeof junk) > 0)
                ;
            t.c_cc[VMIN] = 1;
            t.c_cc[VTIME] = 0;
            tcsetattr(STDIN_FILENO, TCSANOW, &t);
        } else if (c >= 32 && c < 127 && len < MAX_INPUT) { 
            buf[len++] = (char)c;
            buf[len] = '\0';
            draw_prompt(buf);
        }
    }
}