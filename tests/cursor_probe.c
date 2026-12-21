/*
 * cursor_probe -- checks CSI SPACE p (1.12, cursor on/off) on a real or
 * emulated Amiga by reading the pixels of the cursor's cell. Opens the
 * device given as argument (default DEVS:ibmcon.device) on a Workbench
 * window and prints PASS/FAIL per case (also to the file given as second
 * argument).
 *
 * Build: vc +aos68k -O1 -o cursor_probe cursor_probe.c -lamiga
 */
#include <exec/types.h>
#include <exec/io.h>
#include <intuition/intuition.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <stdio.h>
#include <string.h>

struct IntuitionBase *IntuitionBase;
struct GfxBase *GfxBase;
static struct Window *win;
static struct IOStdReq *io;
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

/* Pixels of the cell (0-based) that differ from the empty corner cell. */
static int lit(int col, int row)
{
    struct RastPort *rp = win->RPort;
    int w = rp->Font->tf_XSize, h = rp->Font->tf_YSize, x, y, n = 0;
    ULONG bg = ReadPixel(rp, 40 * w, 5 * h);

    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++)
            if (ReadPixel(rp, col * w + x, row * h + y) != bg) n++;
    return n;
}

/* The cell must be a full block (shown) or empty (hidden). */
static void expect(const char *name, int col, int row, int shown)
{
    struct TextFont *f = win->RPort->Font;
    int n = lit(col, row), want = shown ? f->tf_XSize * f->tf_YSize : 0;
    char line[160];

    sprintf(line, "%s %s: %d pixels, want %d\n", n == want ? "PASS" : "FAIL", name, n, want);
    if (n != want) failures++;
    say(line);
}

static int openit(const char *dev)
{
    io->io_Data = win;
    io->io_Length = sizeof(struct Window);
    return OpenDevice((STRPTR)dev, 0, (struct IORequest *)io, 0);
}

int main(int argc, char **argv)
{
    struct MsgPort *port;
    const char *dev = argc > 1 ? argv[1] : "DEVS:ibmcon.device";
    char line[128];

    if (argc > 2) logfh = Open((STRPTR)argv[2], MODE_NEWFILE);
    IntuitionBase = (struct IntuitionBase *)OpenLibrary("intuition.library", 36);
    GfxBase = (struct GfxBase *)OpenLibrary("graphics.library", 36);
    win = OpenWindowTags(NULL, WA_Left, 0, WA_Top, 20, WA_InnerWidth, 600, WA_InnerHeight, 160,
                         WA_Title, (ULONG)"cursor_probe", WA_GimmeZeroZero, TRUE,
                         WA_DragBar, TRUE, TAG_DONE);
    port = CreateMsgPort();
    io = (struct IOStdReq *)CreateIORequest(port, sizeof(struct IOStdReq));
    if (!win || !io) { say("FAIL setup\n"); return 20; }
    if (openit(dev)) { sprintf(line, "FAIL cannot open %s\n", dev); say(line); return 20; }
    sprintf(line, "INFO %s", (char *)io->io_Device->dd_Library.lib_IdString); say(line);
    say("\n");

    out("\033[2J\033[H");
    expect("shown by default", 0, 0, 1);
    out("\033[0 p");
    expect("0 p hides", 0, 0, 0);
    out("\033[0 p");
    expect("0 p twice stays hidden", 0, 0, 0);
    out("\033[3;4H");
    expect("no block where the cursor moved", 3, 2, 0);
    expect("no block where it was", 0, 0, 0);
    out("\033[4;1HAB");
    expect("no block after text", 2, 3, 0);
    out("\033[ p");
    expect("SPACE p shows", 2, 3, 1);
    out("\033[0 p\033[1 p");
    expect("1 p shows, both in one write", 2, 3, 1);
    out("\033[1 p");
    expect("1 p twice stays shown", 2, 3, 1);
    out("\033[0"); out(" "); out("p");
    expect("split over writes hides", 2, 3, 0);
    out("\033[5;1H\033[ p\033[0 p\033[ p");
    expect("SPACE p after 0 p in one write", 0, 4, 1);
    out("\033[6n");
    expect("CSI n is still ignored", 0, 4, 1);

    out("\033[0 p");
    CloseDevice((struct IORequest *)io);
    if (openit(dev)) { say("FAIL reopen\n"); return 20; }
    out("\033[2J\033[H");
    expect("a new opener starts shown", 0, 0, 1);
    sprintf(line, "DONE %d failures\n", failures); say(line);

    CloseDevice((struct IORequest *)io);
    DeleteIORequest((struct IORequest *)io);
    DeleteMsgPort(port);
    CloseWindow(win);
    if (logfh) Close(logfh);
    CloseLibrary((struct Library *)GfxBase);
    CloseLibrary((struct Library *)IntuitionBase);
    return failures ? 5 : 0;
}
