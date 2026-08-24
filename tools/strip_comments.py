#!/usr/bin/env python3
import os
import re
import sys

PROJECT_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
SRC_ROOT = os.path.join(PROJECT_ROOT, "src")

def strip_cpp_comments(code: str) -> str:
    result = []
    i = 0
    n = len(code)
    in_string = False
    string_char = None

    while i < n:
        c = code[i]

        if not in_string:
            if c in ('"', "'"):
                in_string = True
                string_char = c
                result.append(c)
                i += 1
                continue
        else:
            if c == '\\':
                result.append(c)
                i += 1
                if i < n:
                    result.append(code[i])
                    i += 1
                continue
            if c == string_char:
                in_string = False
                string_char = None
            result.append(c)
            i += 1
            continue

        if code[i:i+2] == '/*':
            j = code.find('*/', i + 2)
            if j == -1:
                break
            newlines = code[i:j+2].count('\n')
            result.append('\n' * newlines)
            i = j + 2
            continue

        if code[i:i+2] == '//':
            j = code.find('\n', i + 2)
            if j == -1:
                break
            i = j
            continue

        result.append(c)
        i += 1

    cleaned_code = ''.join(result)
    
    lines = [line.rstrip() for line in cleaned_code.splitlines()]
    collapsed_lines = []
    prev_blank = False
    for line in lines:
        is_blank = (len(line) == 0)
        if is_blank and prev_blank:
            continue
        collapsed_lines.append(line)
        prev_blank = is_blank

    return '\n'.join(collapsed_lines) + '\n'

def strip_python_comments(code: str) -> str:
    result = []
    lines = code.splitlines(True)
    if not lines:
        return ""

    first_line_shebang = ""
    if lines[0].startswith("#!"):
        first_line_shebang = lines[0]
        code = "".join(lines[1:])

    i = 0
    n = len(code)
    in_string = False
    string_char = None
    triple_quote = False

    while i < n:
        c = code[i]

        if not in_string:
            if code[i:i+3] in ('"""', "'''"):
                in_string = True
                string_char = code[i:i+3]
                triple_quote = True
                result.append(string_char)
                i += 3
                continue
            elif c in ('"', "'"):
                in_string = True
                string_char = c
                triple_quote = False
                result.append(c)
                i += 1
                continue
            elif c == '#':
                j = code.find('\n', i + 1)
                if j == -1:
                    break
                i = j
                continue
        else:
            if c == '\\':
                result.append(c)
                i += 1
                if i < n:
                    result.append(code[i])
                    i += 1
                continue
            if triple_quote and code[i:i+3] == string_char:
                result.append(string_char)
                in_string = False
                string_char = None
                triple_quote = False
                i += 3
                continue
            elif not triple_quote and c == string_char:
                result.append(c)
                in_string = False
                string_char = None
                i += 1
                continue

        result.append(c)
        i += 1

    cleaned_code = first_line_shebang + "".join(result)
    
    lines = [line.rstrip() for line in cleaned_code.splitlines()]
    collapsed_lines = []
    prev_blank = False
    for line in lines:
        is_blank = (len(line) == 0)
        if is_blank and prev_blank:
            continue
        collapsed_lines.append(line)
        prev_blank = is_blank

    return '\n'.join(collapsed_lines) + '\n'

def process_file(path: str) -> bool:
    with open(path, 'r', encoding='utf-8', errors='replace') as f:
        original = f.read()

    if path.endswith(('.cpp', '.h', '.c', '.hpp')):
        cleaned = strip_cpp_comments(original)
    elif path.endswith('.py'):
        cleaned = strip_python_comments(original)
    else:
        return False

    if cleaned == original:
        return False

    with open(path, 'w', encoding='utf-8') as f:
        f.write(cleaned)
    return True

def main():
    changed = []
    skipped = []

    cpp_targets = []
    for dirpath, dirnames, filenames in os.walk(SRC_ROOT):
        dirnames[:] = [d for d in dirnames if not d.startswith('.')]
        for fname in filenames:
            if fname.endswith(('.cpp', '.h', '.c', '.hpp')):
                cpp_targets.append(os.path.join(dirpath, fname))

    py_targets = []
    for root, dirs, files in os.walk(PROJECT_ROOT):
        dirs[:] = [d for d in dirs if not d.startswith('.') and d not in ('build', '.pio', 'lib', 'venv', 'env')]
        for fname in files:
            if fname.endswith('.py') and fname != 'strip_comments.py':
                py_targets.append(os.path.join(root, fname))

    all_targets = cpp_targets + py_targets

    for fpath in all_targets:
        rel = os.path.relpath(fpath, PROJECT_ROOT)
        try:
            if process_file(fpath):
                changed.append(rel)
                print(f"  [OK] {rel}")
            else:
                skipped.append(rel)
        except Exception as e:
            print(f"  [ERR] {rel}: {e}", file=sys.stderr)

    print(f"\nToplam: {len(changed)} dosya temizlendi, {len(skipped)} dosya değişmedi.")

if __name__ == "__main__":
    main()

