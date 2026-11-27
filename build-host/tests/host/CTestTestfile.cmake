# CMake generated Testfile for 
# Source directory: /home/raf/Code/github/m5/cardputer-tpms/.worktrees/w1-core/tests/host
# Build directory: /home/raf/Code/github/m5/cardputer-tpms/.worktrees/w1-core/build-host/tests/host
# 
# This file includes the relevant testing commands required for 
# testing this directory and lists subdirectories to be tested as well.
add_test("host_tests" "/home/raf/Code/github/m5/cardputer-tpms/.worktrees/w1-core/build-host/tests/host/tpms_host_tests")
set_tests_properties("host_tests" PROPERTIES  _BACKTRACE_TRIPLES "/home/raf/Code/github/m5/cardputer-tpms/.worktrees/w1-core/tests/host/CMakeLists.txt;15;add_test;/home/raf/Code/github/m5/cardputer-tpms/.worktrees/w1-core/tests/host/CMakeLists.txt;0;")
add_test("replay_demo" "bash" "/home/raf/Code/github/m5/cardputer-tpms/.worktrees/w1-core/tests/host/run_replay_demo.sh" "/home/raf/Code/github/m5/cardputer-tpms/.worktrees/w1-core/build-host/apps/tpms_replay/tpms_replay" "/home/raf/Code/github/m5/cardputer-tpms/.worktrees/w1-core/tests/fixtures/replay_demo.jsonl")
set_tests_properties("replay_demo" PROPERTIES  _BACKTRACE_TRIPLES "/home/raf/Code/github/m5/cardputer-tpms/.worktrees/w1-core/tests/host/CMakeLists.txt;17;add_test;/home/raf/Code/github/m5/cardputer-tpms/.worktrees/w1-core/tests/host/CMakeLists.txt;0;")
