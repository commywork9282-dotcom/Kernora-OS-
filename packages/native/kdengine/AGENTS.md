# Working on KDEngine

Read `docs/decisions/0002-kdp.md` (at the top of the repository), then
`docs/WIRE.md`, `docs/ENGINE.md` and `docs/RESCUE.md` here. They are the
contract. If the contract is wrong or unclear, write that in your answer; do not
quietly build something else.

* Work only inside this folder, and only on the files your task names.
* Do not commit, push, install packages, use the network or change the host.
* Build and test with `dev/check` (optionally `dev/check NAME` for one test). It
  runs cmake, ninja and ctest with sanitizers in a Debian 13 container and prints
  the result. No other compiler has the libraries. The build service is already
  running outside your sandbox; never start `dev/build-service` yourself.
* C++20 or C11 as the contract says. No Qt, no boost, no new dependency.
* Every file starts with the two SPDX lines. No other comments in the code: names
  and structure must say it.
* Do not copy code from KWin, wlroots, Weston or any other compositor.
* Input from a client, a file or a device is hostile until it is checked.
* A test must fail when the thing it tests is broken. Do not weaken a test to make
  it pass, and do not report success that `dev/check` did not show.
* End with a short report: what is done, what `dev/check` printed, what is missing
  or uncertain.
