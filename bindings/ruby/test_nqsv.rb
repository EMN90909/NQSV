require 'fiddle'
lib = Fiddle.dlopen(File.expand_path('../c/libnqsv.so', __dir__))
fn = Fiddle::Function.new(lib['nqsv_validate'], [Fiddle::TYPE_VOIDP, Fiddle::TYPE_SIZE_T, Fiddle::TYPE_VOIDP, Fiddle::TYPE_VOIDP], Fiddle::TYPE_INT)
s = "id name score\n1 alice 95\n2 bob 88\n"
r = [0].pack('Q'); c = [0].pack('Q')
rc = fn.call(s, s.bytesize, r, c)
raise 'failed' unless rc == 0 && r.unpack1('Q') == 3 && c.unpack1('Q') == 3
puts 'RUBY_NQSV_OK'
