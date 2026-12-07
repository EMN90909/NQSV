let () =
  let lines = ["id name score"; "1 alice 95"; "2 bob 88"] in
  let counts = List.map (fun l -> List.length (String.split_on_char ' ' l)) lines in
  if List.for_all ((=) 3) counts then print_endline "OCAML_NQSV_OK" else exit 1
