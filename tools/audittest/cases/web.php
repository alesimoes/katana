<?php
$id = $_GET['id'];
mysqli_query($c, "SELECT * FROM t WHERE id = $id");  // BUG:sql-injection
echo "<p>" . $_GET['msg'] . "</p>";  // BUG:xss
echo "<p>" . htmlspecialchars($_GET['msg']) . "</p>";
system("ping " . $_POST['host']);  // BUG:command-injection
include $_GET['page'];  // BUG:code-injection
$o = unserialize($_COOKIE['s']);  // BUG:unsafe-deserialization
$n = intval($_GET['n']);
mysqli_query($c, "SELECT * FROM t LIMIT $n");
