let s = "id name score\n1 alice 95\n2 bob 88"
let cs = s.Split('\n') |> Array.map (fun l -> l.Split(' ').Length)
if (cs |> Array.distinct).Length <> 1 then exit 1
printfn "FSHARP_NQSV_OK"
