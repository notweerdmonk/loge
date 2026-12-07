# MIT License

# Copyright (c) 2026 notweerdmonk

# Permission is hereby granted, free of charge, to any person obtaining a copy
# of this software and associated documentation files (the "Software"), to deal
# in the Software without restriction, including without limitation the rights
# to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
# copies of the Software, and to permit persons to whom the Software is
# furnished to do so, subject to the following conditions:

# The above copyright notice and this permission notice shall be included in all
# copies or substantial portions of the Software.

# THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
# IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
# FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
# AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
# LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
# OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
# SOFTWARE.

.DEFAULT_GOAL= all

export PROJECT_ROOT := $(CURDIR)

examples:
	$(MAKE) -C examples

examples-linux:
	$(MAKE) -C examples linux

examples-windows:
	$(MAKE) -C examples windows

tests:
	$(MAKE) -C tests

verify:
	$(MAKE) -C tests verify

seccomp-exploit:
	$(MAKE) -C seccomp_exploit

logverifier:
	$(MAKE) -C tests/verifier

clean-examples:
	$(MAKE) -C examples clean

clean-tests:
	$(MAKE) -C tests clean

clean-exploit:
	$(MAKE) -C seccomp_exploit clean

clean-logverifier:
	$(MAKE) -C tests/verifier clean

clean: clean-examples clean-tests clean-exploit

.PHONY: examples tests
