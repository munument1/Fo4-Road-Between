"""Run one test, print its output and repeat it as an annotation, so the result is readable without the log."""
import os, subprocess, sys
name, *command = sys.argv[1:]
run = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=300, env={**os.environ, "PYTHONUTF8": "1"})
text = run.stdout.decode("utf-8", "replace").strip()
print(text)
tail = "\n".join(text.splitlines()[-24:])[-3500:]
for a, b in (("%", "%25"), ("\r", ""), ("\n", "%0A")): tail = tail.replace(a, b)
print(f"::{'error' if run.returncode else 'notice'} title={name} (exit {run.returncode})::{tail or 'no output'}")
sys.exit(1 if run.returncode else 0)
