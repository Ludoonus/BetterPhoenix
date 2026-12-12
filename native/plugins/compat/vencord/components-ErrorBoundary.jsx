// @components/ErrorBoundary shim: real React error boundary.
import React from "react";

export default class ErrorBoundary extends React.Component {
    static wrap(Component, options = {}) {
        return function Wrapped(props) {
            return <ErrorBoundary {...options}><Component {...props} /></ErrorBoundary>;
        };
    }
    componentDidCatch(error, info) { this.props.onError?.({ error, info }); }
    constructor(props) {
        super(props);
        this.state = { error: null };
    }
    static getDerivedStateFromError(error) {
        return { error };
    }
    render() {
        if (this.state.error) {
            const fallback = this.props.fallback;
            return typeof fallback === "function" ? fallback() : fallback ?? null;
        }
        return this.props.children;
    }
}