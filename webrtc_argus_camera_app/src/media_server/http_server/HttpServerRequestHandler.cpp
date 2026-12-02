/*
 * SPDX-FileCopyrightText: Copyright (c) 2024 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
 * SPDX-License-Identifier: MIT
 *
 * Permission is hereby granted, free of charge, to any person obtaining a
 * copy of this software and associated documentation files (the "Software"),
 * to deal in the Software without restriction, including without limitation
 * the rights to use, copy, modify, merge, publish, distribute, sublicense,
 * and/or sell copies of the Software, and to permit persons to whom the
 * Software is furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL
 * THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
 * FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
 * DEALINGS IN THE SOFTWARE.
 */

#include <string.h>
#include <iostream>

#include "HttpServerRequestHandler.h"
#include "logger.h"
#include "error_code.h"

using namespace std;

#define FILE_API "/api/file"
#define LOGIN_API "/api/user/login"
#define CREDENTIAL_LENGTH 200

int log_message(const struct mg_connection *conn, const char *message)
{
    fprintf(stderr, "%s\n", message);
    LOG(verbose) << "HTTP SERVER: " << message << endl;
    return 0;
}

static struct CivetCallbacks _callbacks;
const struct CivetCallbacks * getCivetCallbacks()
{
    //memset(&_callbacks, 0, sizeof(_callbacks));
    _callbacks.log_message = &log_message;
    return &_callbacks;
}

/* ---------------------------------------------------------------------------
**  Civet HTTP callback
** -------------------------------------------------------------------------*/
class RequestHandler : public CivetHandler
{
  public:
    RequestHandler(std::string uri, HttpServerRequestHandler::httpFunction & func):  m_uri(uri)
                                                                                   , m_func(func)
    {
    }

    bool extractCookieField(const char* cookie, const char* fieldName, char* fieldValue, size_t fieldSize)
    {
        int ret = mg_get_cookie(cookie, fieldName, fieldValue, fieldSize);
        if (ret == -1)
        {
            LOG(error) << "either Cookie header is not present at all or the requested parameter is not found" << endl;
            return false;
        }
        if (ret == -2)
        {
            LOG(error) << "destination buffer is NULL, zero length or too small to hold the cookie value" << endl;
            return false;
        }
        if (fieldValue[0] == '\0')
        {
            LOG(error) << "failed to extract " << fieldName << endl;
            return false;
        }
        return true;
    }


    bool handle(CivetServer *server, struct mg_connection *conn)
    {
        bool ret = false;
        Json::Value response;
        Json::Value req;
        ErrorCode result;
        const struct mg_request_info *req_info = mg_get_request_info(conn);
        if(req_info == NULL)
        {
            LOG(error) << "req_info is NULL "<< std::endl;
            return ret;
        }

        {
            LOG(info) << "uri:" << req_info->request_uri << std::endl;
            LOG(info) << "method:" << req_info->request_method << std::endl;
        }

        if (m_uri.back() != '*')
        {
            if (m_uri != req_info->request_uri)
            {
                LOG(error) << "Wrong API uri:" << req_info->request_uri << " Please use correct uri: "<< m_uri << std::endl;
                return ret;
            }
        }
        // read input
        Json::Value  in;
        result = this->getInputMessage(req_info, conn, in);
        if (result == ErrorCode::NoError)
        {
            req["url"] = req_info->request_uri;
            req["method"] = req_info->request_method;
            req["query"] = req_info->query_string != NULL ? req_info->query_string : "";
            req["remote_addr"] = req_info->remote_addr;
            req["remote_user"] = req_info->remote_user != NULL ? req_info->remote_user : "";
            // invoke API implementation
            {
                // ignore multi-user support
                result = m_func(req, in, response, conn);
                LOG(info) << "response: " << response.toStyledString() << endl;
            }
        }
        else
        {
            response = in;
        }
        return httpResponseHandler(result, response, conn);
    }

    bool httpResponseHandler(ErrorCode& result, Json::Value& response, struct mg_connection *conn)
    {
        if (result == ErrorCode::NoError)
        {
            mg_printf(conn,"HTTP/1.1 200 OK\r\n");
        }
        else
        {
            std::pair<int, string> http_err_code = translateErrorCodeToCameraHttpErrorCode(result);
            string response = string("HTTP/1.1 ") + to_string(http_err_code.first) + " " + http_err_code.second;
            mg_printf(conn, "%s\r\n", response.c_str());
        }
        mg_printf(conn,"Access-Control-Allow-Origin: *\r\n");
        string content_type;
        if (response.isObject())
        {
            content_type = response.get("content_type", "").asString();
        }
        std::string answer;
        if (content_type.empty() == false)
        {
            answer = response.get("data", "").asString();
            mg_printf(conn,"Content-Type: image/jpeg\r\n");
        }
        else
        {
            string ans (Json::writeString(m_writerBuilder, response));
            answer = ans;
            mg_printf(conn,"Content-Type: text/plain\r\n");
        }
        mg_printf(conn,"Content-Length: %zd\r\n", answer.size());
        mg_printf(conn,"Connection: close\r\n");
        mg_printf(conn,"\r\n");
        mg_write(conn,answer.c_str(),answer.size());
        return true;
    }

    bool handleGet(CivetServer *server, struct mg_connection *conn)
    {
        return handle(server, conn);
    }
    bool handlePost(CivetServer *server, struct mg_connection *conn)
    {
        return handle(server, conn);
    }
    bool handlePut(CivetServer *server, struct mg_connection *conn)
    {
        return handle(server, conn);
    }
    bool handleDelete(CivetServer *server, struct mg_connection *conn)
    {
        return handle(server, conn);
    }

  private:
    std::string                                 m_uri;
    HttpServerRequestHandler::httpFunction      m_func;
    Json::StreamWriterBuilder                   m_writerBuilder;
    Json::CharReaderBuilder                     m_readerBuilder;


    ErrorCode getInputMessage(const struct mg_request_info *req_info, struct mg_connection *conn, Json::Value& out)
    {
        //Return if content length is zero otherwise procede to check content type
        if(req_info == NULL || conn == NULL)
        {
            out = Json::nullValue;
            string error_message = "Request Information is null";
            LOG(error) << error_message << std::endl;
            SET_ERROR2(ErrorCode::InvalidParameterError, out, error_message.c_str())
            return ErrorCode::InvalidParameterError;
        }
        // TODO: write a function for it
        if(strcmp(req_info->request_uri, FILE_API) == 0)
        {
            return ErrorCode::NoError;
        }

        long long tlen = req_info->content_length;
        if (tlen > 0)
        {
            //intitize variables
            std::string body;
            unsigned long long rlen;
            long long nlen = 0;
            char buf[1024];
            while (nlen < tlen)
            {
                rlen = tlen - nlen;
                if (rlen > sizeof(buf))
                {
                    rlen = sizeof(buf);
                }
                rlen = mg_read(conn, buf, (size_t)rlen);
                if (rlen <= 0)
                {
                    break;
                }
                try
                {
                    body.append(buf, rlen);
                }
                catch(const std::exception& e)
                {
                    LOG(error) << "Exception while fetching content data" << endl;
                    break;
                }
                nlen += rlen;
            }
            // parse in
            std::unique_ptr<Json::CharReader> reader(m_readerBuilder.newCharReader());
            std::string errors;
            if (!reader->parse(body.c_str(), body.c_str() + body.size(), &out, &errors))
            {
                out = Json::nullValue;
                string error_message = string("Received unknown message:") + body + string(" errors:") + errors;
                LOG(error) << error_message << std::endl;
                SET_ERROR2(ErrorCode::InvalidParameterError, out, error_message.c_str())
                return ErrorCode::InvalidParameterError;
            }
        }
        return ErrorCode::NoError;
    }
};

/* ---------------------------------------------------------------------------
**  Constructor
** -------------------------------------------------------------------------*/
HttpServerRequestHandler::HttpServerRequestHandler(std::shared_ptr<CivetServer> m_civetServer)
{
    m_civet = m_civetServer;
    LOG(info) << "Civetweb version: v" << mg_version() << endl;
}

void HttpServerRequestHandler::addRequestHandler(std::map<std::string,httpFunction>& func)
{
    // register handlers
    for (auto it : func)
    {
        m_civet->addHandler(it.first, new RequestHandler(it.first, it.second));
    }
}
