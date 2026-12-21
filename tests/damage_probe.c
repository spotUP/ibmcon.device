/*
 * damage_probe -- checks IBMCMD_GETDAMAGE (1.13, what was drawn since the
 * last call) on a real or emulated Amiga. Opens the device given as argument
 * (default DEVS:ibmcon.device) on a Workbench window and prints PASS/FAIL
 * per case (also to the file given as second argument).
 *
 * Build: vc +aos68k -O1 -o damage_probe damage_probe.c -lamiga
 */
#include <exec/types.h>
#include <exec/io.h>
#include <exec/errors.h>
#include <intuition/intuition.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <stdio.h>
#include <string.h>

#define IBMCMD_GETDAMAGE 0x7FE4
#define MAXROWS 200

struct Damage
{
    WORD rows, top, bottom, n;
    UBYTE redraw[MAXROWS];
};

struct IntuitionBase *IntuitionBase;
static struct IOStdReq *io;
static struct Damage dmg;
static BPTR logfh;
static int failures;

static void say(const char *text)
{
    PutStr((STRPTR)text);
    if (logfh) FPuts(logfh, (STRPTR)text);
}

static void out(const char *s)
{
    io->io_Command = CMD_WRITE;
    io->io_Data = (APTR)s;
    io->io_Length = strlen(s);
    DoIO((struct IORequest *)io);
}

static int damage(APTR data, ULONG length)
{
    io->io_Command = IBMCMD_GETDAMAGE;
    io->io_Data = data;
    io->io_Length = length;
    io->io_Actual = 0;
    DoIO((struct IORequest *)io);
    return io->io_Error;
}

static void verdict(const char *name, int ok, const char *detail)
{
    char line[256];

    sprintf(line, "%s %s%s%s\n", ok ? "PASS" : "FAIL", name, ok ? "" : ": ", ok ? "" : detail);
    if (!ok) failures++;
    say(line);
}

/* Scroll n of top..bottom, and exactly the rows first..last (0 = none). */
static void expect(const char *name, int top, int bottom, int n, int first, int last)
{
    char detail[160];
    int r, ok, bad = 0;

    memset(&dmg, 0x55, sizeof(dmg));
    if (damage(&dmg, sizeof(dmg)))
    {
        sprintf(detail, "error %d", io->io_Error);
        verdict(name, 0, detail);
        return;
    }
    ok = io->io_Actual == 8 + (ULONG)dmg.rows && dmg.n == n
         && (n == 0 || (dmg.top == top && dmg.bottom == bottom));
    for (r = 1; r <= dmg.rows && r <= MAXROWS; r++)
        if (dmg.redraw[r - 1] != (first && r >= first && r <= last))
        {
            ok = 0;
            if (!bad) bad = r;
        }
    sprintf(detail, "actual %ld rows %d scroll %d..%d by %d, first wrong row %d",
            (long)io->io_Actual, dmg.rows, dmg.top, dmg.bottom, dmg.n, bad);
    verdict(name, ok, detail);
}

/* The call must fail with this error and keep the damage. */
static void refuse(const char *name, APTR data, ULONG length, int error)
{
    char detail[80];
    int got = damage(data, length);

    sprintf(detail, "error %d, want %d", got, error);
    verdict(name, got == error, detail);
}

int main(int argc, char **argv)
{
    struct MsgPort *port;
    struct Window *win;
    const char *dev = argc > 1 ? argv[1] : "DEVS:ibmcon.device";
    char line[128];
    int rows;

    if (argc > 2) logfh = Open((STRPTR)argv[2], MODE_NEWFILE);
    IntuitionBase = (struct IntuitionBase *)OpenLibrary("intuition.library", 36);
    win = OpenWindowTags(NULL, WA_Left, 0, WA_Top, 20, WA_InnerWidth, 640, WA_InnerHeight, 200,
                         WA_Title, (ULONG)"damage_probe", WA_GimmeZeroZero, TRUE,
                         WA_DragBar, TRUE, TAG_DONE);
    port = CreateMsgPort();
    io = (struct IOStdReq *)CreateIORequest(port, sizeof(struct IOStdReq));
    if (!win || !io) { say("FAIL setup\n"); return 20; }
    io->io_Data = win;
    io->io_Length = sizeof(struct Window);
    if (OpenDevice((STRPTR)dev, 0, (struct IORequest *)io, 0))
    {
        sprintf(line, "FAIL cannot open %s\n", dev); say(line); return 20;
    }

    out("\033[2J\033[H");
    if (damage(&dmg, sizeof(dmg)))
    {
        sprintf(line, "FAIL GETDAMAGE error %d\n", io->io_Error); say(line);
        failures++;
        goto done;
    }
    rows = dmg.rows;

    out("\033[2;1Hsame");
    expect("text marks its row", 0, 0, 0, 2, 2);
    out("\033[2;1Hsame");
    expect("the same text again marks it again", 0, 0, 0, 2, 2);
    expect("a second call returns nothing", 0, 0, 0, 0, 0);
    out("\033[5;5H");
    expect("a cursor move marks nothing", 0, 0, 0, 0, 0);

    sprintf(line, "\033[%d;1H\n", rows); out(line);
    expect("line feed at the bottom", 1, rows, 1, rows, rows);
    sprintf(line, "\033[%d;1H\n\n\n", rows); out(line);
    expect("three line feeds add up", 1, rows, 3, rows - 2, rows);
    out("\033[2S");
    expect("CSI S", 1, rows, 2, rows - 1, rows);
    out("\033[2T");
    expect("CSI T", 1, rows, -2, 1, 2);
    out("\033[5;1H\033[2L");
    expect("CSI L", 5, rows, -2, 5, 6);
    out("\033[5;1H\033[2M");
    expect("CSI M", 5, rows, 2, rows - 1, rows);
    sprintf(line, "\033[%d;1Htext\033[1S", rows); out(line);
    expect("a marked row moves with the scroll", 1, rows, 1, rows - 1, rows);

    out("\033[6;1Hchars\033[H");
    damage(&dmg, sizeof(dmg));
    out("\033[6;2H\033[2@");
    expect("CSI @", 0, 0, 0, 6, 6);
    out("\033[6;2H\033[2P");
    expect("CSI P", 0, 0, 0, 6, 6);
    out("\033[6;2H\033[2X");
    expect("CSI X", 0, 0, 0, 6, 6);

    out("\033[5;1H\033[1M\033[8;1H\033[1M");
    expect("two regions: no scroll, both marked", 0, 0, 0, 5, rows);
    out("\033[1S\033[1T");
    expect("up then down: no scroll, all marked", 0, 0, 0, 1, rows);
    out("\033[2J");
    expect("clear marks every row", 0, 0, 0, 1, rows);

    out("\033[3;1Hkept");
    refuse("a short buffer", &dmg, 8 + rows - 1, IOERR_BADLENGTH);
    refuse("no buffer", NULL, sizeof(dmg), IOERR_BADADDRESS);
    refuse("an odd buffer", (UBYTE *)&dmg + 1, sizeof(dmg) - 1, IOERR_BADADDRESS);
    expect("a refused call keeps the damage", 0, 0, 0, 3, 3);

done:
    sprintf(line, "DONE %d failures\n", failures); say(line);
    CloseDevice((struct IORequest *)io);
    DeleteIORequest((struct IORequest *)io);
    DeleteMsgPort(port);
    CloseWindow(win);
    CloseLibrary((struct Library *)IntuitionBase);
    if (logfh) Close(logfh);
    return failures ? 10 : 0;
}
