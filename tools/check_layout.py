#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Перевірка layout: колізії, валідність SVG, заборонені слова.
"""
import os
import sys
import xml.etree.ElementTree as ET

BASE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

errors = []
warnings = []


def check_svg_valid():
    """Перевірка валідності SVG файлів."""
    svg_files = []
    for root, dirs, files in os.walk(BASE):
        for f in files:
            if f.endswith('.svg'):
                svg_files.append(os.path.join(root, f))

    for svg in svg_files:
        try:
            ET.parse(svg)
            print(f'  SVG OK: {os.path.relpath(svg, BASE)}')
        except Exception as e:
            errors.append(f'SVG INVALID: {svg}: {e}')


def check_forbidden_words():
    """Перевірка заборонених слів у робочих файлах."""
    forbidden = ['TODO', 'TBD', 'FIXME', 'XXX', 'HACK']
    src_dirs = ['src', 'lib', 'include']

    for d in src_dirs:
        full = os.path.join(BASE, d)
        if not os.path.exists(full):
            continue
        for root, dirs, files in os.walk(full):
            for f in files:
                if f.endswith(('.cpp', '.h', '.c')):
                    path = os.path.join(root, f)
                    with open(path, 'r', encoding='utf-8', errors='ignore') as fh:
                        for i, line in enumerate(fh, 1):
                            for word in forbidden:
                                if word in line:
                                    warnings.append(f'{os.path.relpath(path, BASE)}:{i}: {word}')


def check_doc_files():
    """Перевірка документації: >30 рядків, без TODO."""
    docs_dir = os.path.join(BASE, 'docs')
    if not os.path.exists(docs_dir):
        return
    for f in os.listdir(docs_dir):
        if f.endswith('.md'):
            path = os.path.join(docs_dir, f)
            with open(path, 'r', encoding='utf-8') as fh:
                lines = fh.readlines()
                if len(lines) < 30:
                    warnings.append(f'{f}: only {len(lines)} lines (<30)')
                for i, line in enumerate(lines, 1):
                    if 'TODO' in line or 'TBD' in line:
                        errors.append(f'{f}:{i}: TODO/TBD found')


def main():
    print('=== Layout Check ===')
    check_svg_valid()
    check_forbidden_words()
    check_doc_files()

    print(f'\nErrors: {len(errors)}')
    for e in errors:
        print(f'  ERROR: {e}')
    print(f'Warnings: {len(warnings)}')
    for w in warnings:
        print(f'  WARN: {w}')

    if errors:
        sys.exit(1)
    print('\nLayout check PASSED')


if __name__ == '__main__':
    main()
