# TestRunner
A simple C++ unit test framework.
Don't use this framework in your project. There are much better frameworks available. For example, Google's googletest (https://github.com/google/googletest).

# Why?
This framework was created mainly for research purposes to see how it could be done. It was also created to test AVR code with minimal external dependencies.

# How to use
The build uses [Ninja](https://ninja-build.org/). Run `ninja` to build and run the self test with GCC (the default), or pick a configuration:

    ninja                 # GCC, C++26 (default)
    ninja test-clang      # Clang, C++26
    ninja test            # both
    ninja -f clang.ninja  # one configuration on its own

Build output goes to `build/gcc/` and `build/clang/`.

To use TestRunner in your own project, compile `src/testrunner.cc` and `src/testrunner_main.cc` into your test binary, add `include/` to the include path, and include "testrunner/testrunner.hh" in your unit test files.

TestRunner is built as C++26 and is moving towards C++26 reflection, which currently requires GCC 16 or newer.

# Simplest possible test

your_first_test.cc:

    #include <testrunner/testrunner.hh>

    TEST(ThisTestNeverFails) {
      TestRunner::assert_true(true);
    }

That's it :)
