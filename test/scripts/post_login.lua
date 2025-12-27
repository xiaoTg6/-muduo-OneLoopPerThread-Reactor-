wrk.method = "POST"
wrk.path   = "/login"
wrk.headers["Host"] = "127.0.0.1"
--wrk.headers["Connection"] = "keep-alive"
wrk.headers["Content-Type"] = "application/x-www-form-urlencoded"

wrk.body = "user=alice&pass=123456"

function request()
  return wrk.format(nil, wrk.path)
end