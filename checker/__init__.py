"""A second opinion on assembly plans.

This package reads the design file by itself and replays a plan step by step. It shares no code with
the planner, and it works differently: the furniture is cut along every surface into a grid of
cells, and movements are judged line by line in that grid.
"""
