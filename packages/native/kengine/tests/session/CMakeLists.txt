# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
foreach(test
  test_off_starts_plasma
  test_two_bad_starts
  test_end_stops_engine
  test_login_screen
  test_crash_starts_plasma
  test_healthy_resets
  test_broken_attempts
  test_on_refuses
  test_state_atomic
  test_collect_logs
  test_bad_reason
  test_path_spaces
  test_other_session
  test_no_services
  test_status
)
  add_test(NAME session.${test}
    COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/${test}.sh")
endforeach()
