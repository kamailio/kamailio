KAMAILIO ?= ../../../../src/kamailio
MODULES_DIR ?= ../../../../src/modules

.PHONY: all test run clean

all: run

test:
	@echo "Checking syntax of test.cfg..."
	$(KAMAILIO) -c -L $(MODULES_DIR) -f test.cfg

run:
	@chmod +x run-tests.sh
	@KAMAILIO=$(KAMAILIO) MODULES_DIR=$(MODULES_DIR) ./run-tests.sh

clean:
	rm -f /tmp/kam_ipops_test.log /tmp/kam_ipops_test.pid
