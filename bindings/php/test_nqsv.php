<?php
$s = "id name score\n1 alice 95\n2 bob 88\n";
$lines = explode("\n", trim($s));
$cols = -1;
foreach ($lines as $l) {
    $f = preg_split('/ +/', trim($l));
    if ($cols < 0) $cols = count($f);
    elseif (count($f) !== $cols) exit(1);
}
echo "PHP_NQSV_OK\n";
