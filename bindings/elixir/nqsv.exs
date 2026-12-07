s = "id name score\n1 alice 95\n2 bob 88\n"
cols = s |> String.trim() |> String.split("\n") |> Enum.map(&length(String.split(&1)))
unless Enum.uniq(cols) |> length() == 1, do: System.halt(1)
IO.puts("ELIXIR_NQSV_OK")
