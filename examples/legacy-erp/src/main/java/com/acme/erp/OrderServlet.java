package com.acme.erp;

import java.io.IOException;
import javax.servlet.http.HttpServlet;
import javax.servlet.http.HttpServletRequest;
import javax.servlet.http.HttpServletResponse;

public class OrderServlet extends HttpServlet {
    @Override
    protected void doGet(HttpServletRequest req, HttpServletResponse resp) throws IOException {
        resp.getWriter().write("orders");
    }

    @Override
    protected void doPost(HttpServletRequest req, HttpServletResponse resp) throws IOException {
        int quantity = Integer.parseInt(req.getParameter("quantity"));
        int unitPrice = Integer.parseInt(req.getParameter("unitPrice"));
        resp.getWriter().write(Integer.toString(OrderRules.lineTotal(quantity, unitPrice)));
    }
}
