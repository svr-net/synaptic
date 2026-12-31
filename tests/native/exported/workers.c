/* Calls the functions workers.synaptic exports, from C: workers.js has a WebAssembly library
 * call them in workers and keep the program's files. Natively the files are the machine's. */
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include "workers.h"

static const char* const kNote = "/tmp/synaptic-workers/note";
static const char* const kMoved = "/tmp/synaptic-workers/moved";

/* What went wrong in the last call, or "ok". */
static void report(void) {
  const char* error = synaptic_error();
  fputs(error != NULL ? error : "ok\n", stdout);
}

int main(void) {
  const uint8_t bytes[] = {1, 2, 3};
  printf("total: %" PRId64 "\n", total(bytes, 3));
  const int64_t first = turn();
  printf("turns: %" PRId64 " %" PRId64 "\n", first, turn());
  say("hello", strlen("hello"));
  const int64_t two[] = {1, 2};
  printf("third: %" PRId64 "\n", third(two, 2));
  report();

  write_down(kNote, strlen(kNote), "first", strlen("first"));
  add_to(kNote, strlen(kNote), ", then second", strlen(", then second"));
  move_to(kNote, strlen(kNote), kMoved, strlen(kMoved));
  const size_t n = part_of(kMoved, strlen(kMoved), 7, 4);
  printf("part: %.*s\n", (int)n, (const char*)synaptic_result());
  drop_file(kMoved, strlen(kMoved));

  /* The state of the actor is in the store: the program goes on where it ended. */
  synaptic_close();
  printf("after close: %" PRId64 "\n", turn());
  synaptic_close();
  report();
  const char* const kState = "/tmp/synaptic-workers/actors/Turns@all.snap";
  drop_file(kState, strlen(kState));
  synaptic_close();
  report();
  return 0;
}
