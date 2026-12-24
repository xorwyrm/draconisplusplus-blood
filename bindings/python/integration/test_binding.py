#!/usr/bin/env python3
"""Integration test for the Python binding."""

import draconis

s = draconis.SystemInfo()
assert s.get_mem_info().total_bytes > 0
