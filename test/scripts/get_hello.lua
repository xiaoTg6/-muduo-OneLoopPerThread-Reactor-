wrk.method = "GET"
wrk.path   = "/hello"
wrk.headers["Host"] = "127.0.0.1"
wrk.headers["Connection"] = "keep-alive"

function request()
  return wrk.format(nil, wrk.path)
end