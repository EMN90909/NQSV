program test_nqsv
  use iso_c_binding
  implicit none
  interface
    integer(c_int) function nqsv_validate(buf, len, r, c) bind(C, name="nqsv_validate")
      import :: c_char, c_size_t, c_int
      character(kind=c_char), intent(in) :: buf(*)
      integer(c_size_t), value :: len
      integer(c_size_t), intent(out) :: r, c
    end function
  end interface
  character(len=32) :: s
  integer(c_size_t) :: r, c
  integer(c_int) :: rc
  s = "id name score" // char(10) // "1 alice 95" // char(10) // "2 bob 88" // char(10)
  rc = nqsv_validate(s, int(33, c_size_t), r, c)
  if (rc /= 0 .or. r /= 3 .or. c /= 3) stop 1
  print *, "FORTRAN_NQSV_OK"
end program
