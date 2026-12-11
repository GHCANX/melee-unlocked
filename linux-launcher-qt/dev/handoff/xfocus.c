// xfocus <name>: give X input focus to the first top window whose name contains <name> (what a window manager does).
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <stdio.h>
#include <string.h>
static Window find(Display* d, Window w, const char* want) {
  char* name = NULL;
  if (XFetchName(d, w, &name) && name) { int hit = strstr(name, want) != NULL; XFree(name); if (hit) return w; }
  Window r, p, *kids; unsigned n;
  if (!XQueryTree(d, w, &r, &p, &kids, &n)) return 0;
  Window got = 0;
  for (unsigned i = 0; i < n && !got; ++i) got = find(d, kids[i], want);
  if (kids) XFree(kids);
  return got;
}
int main(int argc, char** argv) {
  Display* d = XOpenDisplay(NULL);
  if (!d || argc < 2) return 2;
  Window w = find(d, DefaultRootWindow(d), argv[1]);
  if (!w) { puts("no window"); return 1; }
  XRaiseWindow(d, w); XSetInputFocus(d, w, RevertToParent, CurrentTime); XSync(d, False);
  printf("focused 0x%lx\n", w); return 0;
}
