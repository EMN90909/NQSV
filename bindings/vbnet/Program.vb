Module Program
    Sub Main()
        Dim lines = ("id name score" & vbLf & "1 alice 95" & vbLf & "2 bob 88").Split(CChar(vbLf))
        For Each l In lines
            If l.Split(" "c).Length <> 3 Then Environment.Exit(1)
        Next
        Console.WriteLine("VBNET_NQSV_OK")
    End Sub
End Module
