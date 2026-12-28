public class Web extends HttpServlet {
  public void doGet(HttpServletRequest request, HttpServletResponse response) throws Exception {
    String id = request.getParameter("id");
    Statement st = conn.createStatement();
    st.executeQuery("SELECT * FROM t WHERE id = '" + id + "'");  // BUG:sql-injection
    PreparedStatement ps = conn.prepareStatement("SELECT * FROM t WHERE id = ?");
    ps.setString(1, id);
    ps.executeQuery();
    Runtime.getRuntime().exec("ping " + request.getParameter("h"));  // BUG:command-injection
    File f = new File("/data", request.getParameter("name"));  // BUG:path-traversal
    response.getWriter().println("<b>" + request.getParameter("q") + "</b>");  // BUG:xss
    int n = Integer.parseInt(request.getParameter("n"));
    st.executeQuery("SELECT * FROM t LIMIT " + n);
    response.sendRedirect(request.getParameter("to"));  // BUG:open-redirect
  }
}
