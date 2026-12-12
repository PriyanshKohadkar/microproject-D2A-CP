import os
import json
import subprocess
import urllib.request
import urllib.parse
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from dotenv import load_dotenv
load_dotenv()

# Admin Credentials
ADMIN_USER = "admin"
ADMIN_PASS = "vesit123"
ADMIN_TOKEN = "vesit-admin-session-2026"

# Set via environment variable or paste your Groq key here
GROQ_API_KEY = os.environ.get("GROQ_API_KEY", "")
C_BINARY = "./library.exe" if os.name == "nt" else "./library"


def run_c_cmd(*args):
    """Executes the compiled C binary and returns its JSON stdout."""
    cmd = [C_BINARY] + [str(a) for a in args]
    result = subprocess.run(cmd, capture_output=True, text=True, check=False)
    output = result.stdout.strip()
    if not output:
        return {"ok": False, "message": result.stderr.strip() or "C binary error"}
    return json.loads(output)


def ask_groq_recommendation(user_prompt, available_books):
    """Queries Groq LLM to recommend books strictly from available SQLite inventory."""
    if not available_books:
        return "No books are currently available in stock to recommend."

    catalog_lines = "\n".join(
        f"- ID {b['id']}: \"{b['name']}\" by {b['author']} | Location: {b['location']} | Available: {b['available']}/{b['total']}"
        for b in available_books
    )

    if not GROQ_API_KEY:
        # Helpful fallback if API key is not set during demo
        top = available_books[:2]
        rec_text = "\n".join(
            f"• {b['name']} (ID: {b['id']}) by {b['author']} — Shelf {b['location']} ({b['available']} copies left)"
            for b in top
        )
        return (
            "[Demo Mode — Set GROQ_API_KEY for live LLM reasoning]\n"
            f"Based on our available VESIT Library stock, check out:\n{rec_text}"
        )

    system_prompt = (
        "You are the VESIT Central Library AI Assistant. Recommend 1 to 3 books strictly from the "
        "AVAILABLE CATALOG provided below based on the student's topic or goal. "
        "For every recommended book, explicitly mention its Book ID, Title, Author, and Shelf Location (Column/Row). "
        "Do not invent books that are not in the list. Keep the response concise and helpful."
    )

    payload = {
        "model": "openai/gpt-oss-120b",
        "messages": [
            {"role": "system", "content": system_prompt},
            {
                "role": "user",
                "content": f"AVAILABLE CATALOG:\n{catalog_lines}\n\nSTUDENT REQUEST: {user_prompt}",
            },
        ],
        "temperature": 0.4,
        "max_tokens": 1024,
        "reasoning_effort": "low",
    }
    req = urllib.request.Request(
        "https://api.groq.com/openai/v1/chat/completions",
        data=json.dumps(payload).encode("utf-8"),
        headers={
            "Authorization": f"Bearer {GROQ_API_KEY}",
            "Content-Type": "application/json",
            "User-Agent": "VESIT-Library-System/1.0",
        },
        method="POST",
    )

    try:
        with urllib.request.urlopen(req, timeout=15) as resp:
            data = json.loads(resp.read().decode("utf-8"))
            return data["choices"][0]["message"]["content"].strip()
    except Exception as e:
        return f"Groq API Error: {str(e)}"


class LibraryHandler(SimpleHTTPRequestHandler):
    def send_json(self, obj, status=200):
        body = json.dumps(obj).encode("utf-8")
        self.send_response(status)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def is_admin(self):
        return self.headers.get("X-Admin-Token") == ADMIN_TOKEN

    def do_GET(self):
        parsed = urllib.parse.urlparse(self.path)
        qs = urllib.parse.parse_qs(parsed.query)

        if parsed.path == "/api/stats":
            return self.send_json(run_c_cmd("stats"))

        if parsed.path == "/api/search":
            q = qs.get("q", [""])[0]
            return self.send_json(run_c_cmd("search", q))

        if parsed.path == "/api/book":
            bid = qs.get("id", ["0"])[0]
            return self.send_json(run_c_cmd("get_book", bid))

        if parsed.path == "/api/student_books":
            sid = qs.get("student_id", [""])[0]
            return self.send_json(run_c_cmd("student_books", sid))

        if parsed.path == "/api/overdue":
            if not self.is_admin():
                return self.send_json({"ok": False, "message": "Admin login required."}, 401)
            return self.send_json(run_c_cmd("overdue"))

        return super().do_GET()

    def do_POST(self):
        parsed = urllib.parse.urlparse(self.path)
        length = int(self.headers.get("Content-Length", 0))
        raw = self.rfile.read(length).decode("utf-8")
        form = {k: v[0] for k, v in urllib.parse.parse_qs(raw).items()}

        # Admin Login Endpoint
        if parsed.path == "/api/login":
            user = form.get("username", "").strip()
            pwd = form.get("password", "").strip()
            if user == ADMIN_USER and pwd == ADMIN_PASS:
                return self.send_json({"ok": True, "token": ADMIN_TOKEN, "message": "Admin mode unlocked."})
            return self.send_json({"ok": False, "message": "Invalid admin credentials."}, 401)

        # AI Book Recommendation Endpoint (Public)
        if parsed.path == "/api/recommend":
            prompt = form.get("prompt", "").strip()
            if not prompt:
                return self.send_json({"ok": False, "message": "Please enter a topic or subject."})
            all_books = run_c_cmd("search", "")
            available = [b for b in all_books if b.get("available", 0) > 0]
            reply = ask_groq_recommendation(prompt, available)
            return self.send_json({"ok": True, "recommendation": reply})

        # Protected Admin Operations
        if not self.is_admin():
            return self.send_json({"ok": False, "message": "Unauthorized: Please log in as Admin first."}, 401)

        if parsed.path == "/api/issue":
            return self.send_json(run_c_cmd("issue", form.get("student_id", ""), form.get("book_id", "0")))

        if parsed.path == "/api/renew":
            return self.send_json(run_c_cmd("renew", form.get("issue_id", "0")))

        if parsed.path == "/api/return":
            return self.send_json(run_c_cmd("return", form.get("issue_id", "0")))

        if parsed.path == "/api/add":
            return self.send_json(
                run_c_cmd(
                    "add",
                    form.get("id", "0"),
                    form.get("name", ""),
                    form.get("author", ""),
                    form.get("location", "A/1"),
                    form.get("units", "0"),
                )
            )

        if parsed.path == "/api/delete":
            return self.send_json(run_c_cmd("delete", form.get("id", "0"), form.get("copies", "0")))

        return self.send_json({"ok": False, "message": "Unknown endpoint"}, 404)


if __name__ == "__main__":
    # Initialize SQLite DB via C binary on startup
    run_c_cmd("stats")
    port = 8000
    print(f"VESIT Central Library running at http://localhost:{port}")
    ThreadingHTTPServer(("0.0.0.0", port), LibraryHandler).serve_forever()