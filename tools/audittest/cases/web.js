const express = require('express');
const mongoose = require('mongoose');
const { exec, execFile } = require('child_process');
const fs = require('fs');
const path = require('path');
const app = express();

app.get('/a', (req, res) => {
  const id = req.query.id;
  db.query(`SELECT * FROM t WHERE id = ${id}`);  // BUG:sql-injection
});
app.get('/b', (req, res) => {
  db.query('SELECT * FROM t WHERE id = ?', [req.query.id]);
});
app.get('/c', (req, res) => {
  exec('ls ' + req.query.dir);  // BUG:command-injection
});
app.get('/d', (req, res) => {
  execFile('ls', ['--', req.query.dir]);
});
app.get('/e', (req, res) => {
  res.send('<p>' + req.query.msg + '</p>');  // BUG:xss
});
app.get('/f', (req, res) => {
  res.json({ msg: req.query.msg });
});
app.get('/g', (req, res) => {
  fs.readFile(path.join(__dirname, req.params.name), cb);  // BUG:path-traversal
});
app.get('/h', (req, res) => {
  res.redirect(req.query.url);  // BUG:open-redirect
});
app.get('/i', async (req, res) => {
  await fetch(req.body.url);  // BUG:ssrf
});
app.post('/j', (req, res) => {
  users.findOne({ name: req.body.name, pass: req.body.pass });  // BUG:nosql-injection
});
app.post('/k', (req, res) => {
  eval(req.body.code);  // BUG:code-injection
});
function show() {
  const q = location.hash.slice(1);
  document.getElementById('x').innerHTML = q;  // BUG:xss
  document.getElementById('y').textContent = q;
}
const agent = new https.Agent({ rejectUnauthorized: false });  // BUG:tls-verification-off
