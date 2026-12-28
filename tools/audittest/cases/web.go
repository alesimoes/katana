package main

import (
	"crypto/tls"
	"fmt"
	"net/http"
	"os"
	"os/exec"
	"path/filepath"
	"strconv"
)

func a(w http.ResponseWriter, r *http.Request) {
	id := r.URL.Query().Get("id")
	db.Query("SELECT * FROM t WHERE id = " + id) // BUG:sql-injection
	db.Query("SELECT * FROM t WHERE id = $1", id)
}

func b(w http.ResponseWriter, r *http.Request) {
	exec.Command("sh", "-c", "ls "+r.FormValue("d")).Run() // BUG:command-injection
	exec.Command("ls", "--", r.FormValue("d")).Run()
}

func c(w http.ResponseWriter, r *http.Request) {
	os.Open("/srv/" + r.FormValue("f")) // BUG:path-traversal
	os.Open("/srv/" + filepath.Base(r.FormValue("f")))
	n, _ := strconv.Atoi(r.FormValue("n"))
	db.Query(fmt.Sprintf("SELECT * FROM t LIMIT %d", n))
}

func d() {
	cfg := &tls.Config{InsecureSkipVerify: true} // BUG:tls-verification-off
	_ = cfg
}
