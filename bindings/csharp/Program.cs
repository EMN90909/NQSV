using System.Runtime.InteropServices;
var data = System.Text.Encoding.UTF8.GetBytes("id name score\n1 alice 95\n2 bob 88\n");
int rc = NqsvNative.nqsv_validate(data, (nuint)data.Length, out nuint r, out nuint c);
if (rc != 0 || r != 3 || c != 3) Environment.Exit(1);
Console.WriteLine("CSHARP_NQSV_OK");

static class NqsvNative {
    [DllImport("libnqsv.so")]
    public static extern int nqsv_validate(byte[] buf, nuint len, out nuint rows, out nuint cols);
}
